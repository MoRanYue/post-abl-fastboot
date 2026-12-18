<p align="center">
  <img src="docs/assets/pabl-fb-logo.svg" alt="PABL-FB Logo" width="160" height="160">
</p>

# Post-ABL Fastboot (PABL-FB)

面向高通平台 Android 设备的 Project Mu / EDK2 Post-ABL UEFI 引导与多设备适配项目，基于 `Project-Aloha/mu_aloha_platforms` 构建，在原厂 ABL 之后运行图形化 Fastboot 菜单、UEFI ESP 系统引导及增强调试环境。

> [!CAUTION]
> 本项目仍处于早期实验阶段（Alpha）。
>
> 电池安全警告：不充分的温控和充电设置可能导致意外伤害或者设备掉电，请勿在无人看管时长期令设备处于 PABL-FB 或在 PABL-FB 充电！

## 支持设备与适配状态

| 设备档案 | 机型与代号 | SoC 平台 | 状态 |
| --- | --- | --- | --- |
| `sm8750/lenovo-tb522` | Lenovo Legion Tab Y900 13"（TB522FU / mojito） | SM8750 | ✅ |
| `sm8750/xiaomi-haotian` | Xiaomi 15 Pro（haotian / O2） | SM8750 | ✅ |
| `sm8750/xiaomi-dada` | Xiaomi 15（dada / O3） | SM8750 | ✅ |
| `sm8750/nubia-rm10` | Nubia RedMagic 10 Pro（NX789S） | SM8750 | / |

✅：完整支持；⌛️：验证中；❌：不支持；`/`：参考实现

其他厂商或新增机型请参阅下方多设备适配与厂商速查入口。

## 主要功能

- 三引导目标：可在下列引导目标切换：
  - PABL-FB，方便排查故障或执行操作
  - UEFI ESP
  - Android
  > [!tip]
  > 还支持按住音量减（小米机型为同时按住音量加和音量减）强制进入 PABL-FB，或通过菜单项、命令行进入指定目标，参阅 [重启矩阵](docs/reboot-matrix.md) 了解完整信息。
- 直观菜单状态展示：
  - 设备信息
  - 引导状态
  - 厂商扩展功能，例如板号和系统版本
  - 电池电压
  - 中/英双语界面
- 增强体验的 USB Fastboot：
  - 低电压禁止刷机并提供醒目警告
  - 小米风格的 `partition_ab` 刷入目标，使用一条命令刷写两个插槽
  - 支持按 UFS LUN 刷入分区表（`fastboot flash partition:<LUN>`，默认不擦除 LUN 数据）
  - `fastboot fetch` 导出设备物理分区和逻辑分区（实验性）
  - 支持 `fastboot boot` 从内存引导二进制
  - `fastboot stage emergencyunlockplz` + `fastboot oem unlock-go` 可帮助在设备变砖时解锁 Bootloader 自救
- NO_AVB 高级支持：
  - 通过 `fastboot boot` 或尾随的  `kernel_boot` 引导内核
  - 查询或清零 RPMB 回滚索引（具体风险请先评估相关说明）
  - 完善的 Android 引导支持
- 支持增量 OTA（需要辅助模块）
- 保留用户数据：在锁定设备上保留用户数据刷入，就算 OTA 将固件抹去也可以安全留存数据
- 自动日志留存：自动把启动与内核异常日志留存到 `logfs` 日志分区，方便事后导出排查
- 分级安全门控：
  - 常规操作默认放行；
  - 关键底层校准分区与单端分区表写操作受 `flashing unlock_critical` 保护；
  - RPMB 写操作通过易失开关单独门控

## 多设备适配与厂商速查

新增高通 SoC 或不同 OEM 机型时，通用核心与各厂商扩展能力完全解耦，可按厂商速查指引快速核对配置与兼容性要点：

- [新设备适配完整指南](docs/adaptation/new-device-guide.md)：从原厂固件解包、内存对齐、DXE 补丁逆向、声明式建档到 OTA 空洞映射的完整移植步骤。
- [联想（Lenovo）设备适配速查](docs/adaptation/lenovo.md)：涵盖已验证的 TB522FU 与 TB710FU 等机型的能力开关差异、联想 DXE 补丁经验与 OTA 布局说明。
- [小米（Xiaomi）设备适配速查](docs/adaptation/xiaomi.md)：Xiaomi 15 Pro（`haotian`）与 Xiaomi 15（`dada`）的硬件规格、内存隔离、8 个 Post-ABL DXE 补丁与试机清单。
- [平台底层适配参考](docs/platform-adaptation.md)：高通平台通用硬件内存布局、帧缓冲日志以及多硅片抽象框架说明。

## 快速开始

本节指导你从零安装 PABL-FB。

> [!DANGER]
> 在同系统版本与安全补丁级别下，从原厂 Android 刷入本固件以及后续恢复完整原厂引导与分区表均已实机验证支持双向保留用户数据，即使系统更新覆盖了 PABL-FB 也不会导致数据丢失；操作前仍建议自行备份重要个人数据。
>
> 操作前必须先备份原厂 `boot` 分区，并尽可能完成关键分区全量备份。
>
> 推荐能够自由使用 EDL 功能的用户刷入。使用 Fastboot （仅针对解锁 Bootloader 的用户）或者在 Android 世界写入可能产生意外的行为，甚至导致永久黑砖。你已经被警告过了。

### 刷入镜像

使用 EDL 刷入：

1. 刷入当前活动插槽的 `boot`
2. 修补 GPT4 的主分区表：
   - 根据工具不同，该分区表可能显示为 LUN4 的 `PrimaryGPT` 或者直接显示 `gpt_main4`，先将它读出。
   - 使用一个分区表编辑器删除其中的 `vbmeta_a`，如有 `pvmfw` 系列分区，则一并删去 `pvmfw_a`, `pvmfw_b`
   - 保存修补后的分区表文件并重新通过 EDL 刷入
3. （可选）如果你的设备的当前系统版本不支持 NO_AVB，则需要更换固件分区：
   - 下载一个老版本刷机包，建议使用 2026 年 2 月之前发布的线刷包
   - 提取其中的 `abl` （可能是 `abl.img` 或 `abl.elf`）和 `xbl`（可能是 `xbl.img` 或 `xbl_s.melf`）并通过 EDL 刷入活动插槽。

### 启动到 PABL-FB

用你的 EDL 工具重启到系统。开箱的默认设置是启动到 PABL-FB，以便你快速验证刷入是否成功、NO_AVB 是否正常工作。

如果刷入成功，应当看到设备在 20s 内进入类似下面的界面：

![首次启动 PABL-FB 时的界面](docs/assets/pabl_first_boot.png)

如果你看到设备出现了黄色的报错，说明：

1. 可能遇到了偶发竞态条件，可强制复位（一般是按住电源和音量下）尝试再加载一次。小米设备会在遇到异常时自动重置。
2. 如果问题依旧，可能是当前固件组合不支持 NO_AVB 启动状态，或者刷入的分区表未被正确修补。

### 刷入尾随内核

为了启动到 Android，必须提供一个可用的 ACK 作为尾随内核，建议直接使用刚才备份的内核。

> [!tip] 尾随内核（Trailing Kernel）
> PABL-FB 使用设备的 `boot` 分区存放它本身，对于一个 96 MiB 大小的 `boot` 分区，在刷入 PABL-FB 后，其内部的结构是这样的：
>
> ![刷入 PABL-FB 后的 boot 分区结构示意图](docs/assets/boot_partition_layout_zh_cn.png)
>
> PABL-FB 能够跳转加载偏移后的内核。

从上面的示意图不难看出，可以使用两种命令刷入尾随内核：

```shell
fastboot flash boot path/to/your/kernel/image.img # 兼容名称，自动检测活动插槽，也可以添加插槽后缀，例如 boot_a

fastboot flash kernel_boot path/to/your/kernel/image.img # PABL-FB 名称，自动检测活动插槽，也可以添加插槽后缀，例如 kernel_boot_a
```

> [!note]
> 如果手动指定刷入的插槽，则在目标插槽没有安装 PABL-FB 时刷入操作会失败。

### 切换启动系统

刷入内核后，你已经可以通过 Reboot 菜单重启到 Android 测试了。但是当前设置下，你每次重启设备时启动到的的默认操作系统还是开箱调试配置 PABL-FB。因此请从下方方法中选择一个，将首选启动系统切换为 Android。（当然，如果你需要引导 ESP，也可以测试 ESP 选项）

- 使用电脑：执行命令 `fastboot set-primary-boot android`
- 使用 PABL-FB：用音量键切换选项到 `Toggle Primary Boot OS` 选项后按电源键，直到屏幕上的 `Primary Boot OS` 显示为 `Android (Trailing Boot)`

### 安装附加模块

为了保证全量和增量 OTA 能够正确执行，必须使用 KernelSU 或同系列管理器（例如 [SukiSU Nova](https://github.com/SukiSU-Nova/SukiSU-Nova)）获取 Root 权限，并安装配套的 OTA Bridge 模块。

模块已设计为不需要元模块的形式，并附带一个 WebUI 管理面板。

方式二：在本 Fastboot（PABL-FB）内更新、刷入内核或恢复原厂

1. 就地更新 PABL-FB（保留尾随 Android 内核；支持 `_a` / `_b` / `_ab` 后缀）：

```powershell
fastboot flash pabl_fb <pabl_fb.img>
```

1. 刷入尾随 Android / Linux 内核并启动：

```powershell
fastboot flash kernel_boot <boot.img>
fastboot oem boot-android
```

1. 恢复原厂引导镜像（在还原完整原厂签名镜像前切勿回锁 Bootloader）：

```powershell
fastboot flash raw_boot <stock_boot.img>
```

更多刷入方式、Release 产物命名与安全注意事项请查阅 [构建、校验、目录结构与刷入指南](docs/build-and-flashing.md)。

## 从源码构建

构建环境基于 WSL2 Ubuntu 22.04，可使用统一脚本查看并构建任意已建档设备（默认仍兼容 `scripts/build_pakala.sh`）：

```bash
bash scripts/setup_wsl_env.sh
bash scripts/build.sh --list-devices
bash scripts/build.sh --device sm8750/lenovo-tb522
python3 scripts/verify_rebuilt_images.py --device-spec sm8750/lenovo-tb522
```

构建产物按 `<soc>/<device>/<variant>` 输出至 `output/target/product/`，发布打包与增量编译参数请见 [构建、校验、目录结构与刷入指南](docs/build-and-flashing.md)。

## 详细文档

项目的所有底层技术细节、命令用法与编译刷入说明已按类别整理至 `docs/` 目录：

- [新设备适配完整指南](docs/adaptation/new-device-guide.md)：新机型解包、内存映射、DXE 补丁逆向、声明式建档与 OTA 空洞配置全流程。
- [联想设备适配速查](docs/adaptation/lenovo.md)：联想机型能力开关矩阵（含 TB522FU 与 TB710FU 差异）、DXE 适配要点与校验命令。
- [小米设备适配速查](docs/adaptation/xiaomi.md)：Xiaomi 15 Pro（`haotian`）与 Xiaomi 15（`dada`）内存映射、外置电量计与 DXE 补丁及试机说明。
- [一加设备适配速查](docs/adaptation/oneplus.md)：一加移植起点、配置骨架、安全试机流程与待实机验证项。
- [平台适配与底层补丁](docs/platform-adaptation.md)：内存映射、高分屏帧缓冲适配、Post-ABL DXE 驱动补丁与多硅片厂商解耦架构。
- [启动流程、菜单与分区状态管理](docs/boot-and-partition-management.md)：BDS 启动链路、PMIC 定向重启、`misc` 持久化标志、VerifiedBoot 状态与 A/B 槽位保护。
- [重启方式矩阵](docs/reboot-matrix.md)：按默认启动目标（PABL-FB / Android / UEFI ESP）拆分的各模式间切换与重启速查表。
- [NO_AVB 场景下的 Android 引导实现与限制](docs/android-no-avb-boot.md)：无 `vbmeta` 槽位下引导 Android 与密钥上下文对齐说明。
- [Android 层 OTA 兼容与自动迁移方案](docs/android-ota-bridge.md)：基于无损尾随内核格式、可配置分区策略、多设备清单与瞬态注入的系统更新桥接方案。
- [Fastboot 扩展命令与安全门控](docs/fastboot-commands.md)：分区导出、按 LUN 刷入分区表、分级解锁门控、RPMB 与扩展 OEM 命令速查。
- [日志持久化与排障](docs/logging-and-troubleshooting.md)：保留内存窗口、`logfs` 目录布局、接力刷盘时机与日志导出方式。
- [Fastboot UI 渲染模拟器](docs/fastboot-ui-simulator.md)：宿主机原生编译真实 UI 代码进行菜单、联想 `imagefv` 开机画面（执行提示/更新提示）预览与本地配置持久化。
- [构建、校验、目录结构与刷入指南](docs/build-and-flashing.md)：仓库结构、WSL2 编译校验流程、多设备发布打包与多种刷入方式详解。
