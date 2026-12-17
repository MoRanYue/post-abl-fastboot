<p align="center">
  <img src="docs/assets/pabl-fb-logo.svg" alt="PABL-FB Logo" width="160" height="160">
</p>

# Post-ABL Fastboot (PABL-FB)

面向高通平台 Android 设备的 Project Mu / EDK2 Post-ABL UEFI 引导与多设备适配项目，基于 `Project-Aloha/mu_aloha_platforms` 构建，在原厂 ABL 之后运行图形化 Fastboot 菜单、UEFI ESP 系统引导及增强调试环境。

> [!CAUTION]
> 本项目仍处于早期实验阶段（Alpha）。
>
> 电池温控安全警告：在软件层温控未介入当前机型运行环境的情况下，请勿在高温、低温、散热受阻或无人看管的情况下长时间停留在 Fastboot / UEFI 界面连接电源或充电，以免电池过热、鼓包、起火损坏设备或造成人身伤害（进入操作系统或回到原厂引导后不受此限制）。

## 支持设备与适配状态

项目核心代码已与具体硅片及厂商特性解耦，支持按 SoC 与设备档案扩展多款机型：

| 设备档案 | 机型与代号 | SoC 平台 | 状态 | 说明 |
| --- | --- | --- | --- | --- |
| `sm8750/lenovo-tb522` | Lenovo Legion Tab Y900 13"（TB522FU / mojito） | SM8750 | 已实机验证 | 完整支持、BootImg v4、含联想可选扩展与三洞 OTA 桥接 |
| `sm8750/xiaomi-haotian` | Xiaomi 15 Pro（haotian / O2） | SM8750 | 已实机验证 | BootImg v4，支持 NO_AVB 引导与 FBE 解密，支持有/无 PABL 无损自由切换 |
| `sm8750/xiaomi-dada` | Xiaomi 15（dada / O3） | SM8750 | 编译校验通过（待实机验证） | BootImg v4，适配 1200x2670 面板、小米 NO_AVB 与三洞 OTA 桥接 |
| `sm8750/nubia-rm10` | Nubia RedMagic 10 Pro（NX789S） | SM8750 | 编译校验档案 | 基于通用空厂商实现构建（BootImg v3，待实机进一步完善） |

其他厂商或新增机型请参阅下方多设备适配与厂商速查入口。

## 主要功能

- 三引导目标：可在下列引导目标切换：
  - PABL-FB，方便排查故障或执行操作
  - UEFI ESP
  - Android
  > [!tip]
  > 还支持按住音量减（小米机型为同时按住音量加和音量减）强制进入 PABL-FB，或通过菜单项、命令行进入指定目标，参阅 [重启矩阵](docs/reboot-matrix.md) 了解完整信息。
- 直观菜单状态展示：在菜单内直接展示设备信息、尾随内核状态、按需启用的厂商一致性状态，以及动态刷新的电池电压与关键电量阈值状态；支持中/英双语界面运行时切换与持久化保存
- 增强体验的 USB Fastboot：
  - 低电压禁止刷机并提供醒目警告
  - 小米风格的 `partition_ab` 刷入目标，使用一条命令刷写两个插槽
  - 支持按 UFS LUN 刷入分区表（`fastboot flash partition:<LUN>`，默认不擦除 LUN 数据）
  - 支持 `fastboot fetch` 导出设备物理分区用于排查与备份
  - 支持 `fastboot boot` 与多类型刷入目标
  - 兼容 `fastboot stage emergencyunlockplz` + `fastboot oem unlock-go`：校验暂存令牌后持久置位 FRP 允许解锁位，再进入 AOSP 标准解锁确认流程
- NO_AVB 高级支持：在解锁并关闭校验的设备上支持通过 `fastboot boot` 或 `kernel_boot` 引导内核、查询或清零 RPMB 回滚索引（具体风险请先评估相关说明）
- 按厂商隔离的可选设备扩展：联想专有信息（如设备序列号、区域一致性、硬件主板标识等）与通用核心完全隔离，按各设备档案声明按需启用，互不干扰
- 防意外切槽：启动时自动维护当前 A/B 槽位健康状态，防止多次重启后被动切槽
- 自动日志留存：自动把启动与内核异常日志留存到 `logfs` 日志分区，方便事后导出排查
- 分级安全门控：常规操作默认放行；关键底层校准分区与单端分区表写操作受 `flashing unlock_critical` 保护；RPMB 写操作通过易失开关单独门控
- 和 Android 内核共存：在同一启动分区前段驻留 PABL-FB 并无损封装尾随 Android 内核，双方支持独立升级，并与原厂加密密钥上下文对齐实现双向保数据切换
- OTA 兼容与多设备更新联动：提供独立 KernelSU Android 端桥接模块（免元模块全局挂载），按设备档案自适应不同分区表布局，支持多语言 WebUI（中/英文）、多设备清单校验更新、系统内就地升级 PABL-FB 及一键重启直达菜单

## 多设备适配与厂商速查

新增高通 SoC 或不同 OEM 机型时，通用核心与各厂商扩展能力完全解耦，可按厂商速查指引快速核对配置与兼容性要点：

- [新设备适配完整指南](docs/adaptation/new-device-guide.md)：从原厂固件解包、内存对齐、DXE 补丁逆向、声明式建档到 OTA 空洞映射的完整移植步骤。
- [联想（Lenovo）设备适配速查](docs/adaptation/lenovo.md)：涵盖已验证的 TB522FU 与 TB710FU 等机型的能力开关差异、联想 DXE 补丁经验与 OTA 布局说明。
- [小米（Xiaomi）设备适配速查](docs/adaptation/xiaomi.md)：Xiaomi 15 Pro（`haotian`）与 Xiaomi 15（`dada`）的硬件规格、内存隔离、8 个 Post-ABL DXE 补丁与试机清单。
- [一加（OnePlus）设备适配速查](docs/adaptation/oneplus.md)：基于通用空厂商基线的移植起点、内存与面板排查步骤、试机建议及待实机确认清单。
- [平台底层适配参考](docs/platform-adaptation.md)：高通平台通用硬件内存布局、帧缓冲日志以及多硅片抽象框架说明。

## 快速开始（刷入）

以下以已实机验证的 `sm8750/lenovo-tb522` 为例说明刷入步骤。

> [!NOTE]
> 在同系统版本与安全补丁级别下，从原厂 Android 刷入本固件以及后续恢复完整原厂引导与分区表均已实机验证支持双向保留用户数据，即使系统更新覆盖了 PABL-FB 也不会导致数据丢失；操作前仍建议自行备份重要个人数据。

> [!IMPORTANT]
> 操作前必须先备份原厂 `boot` 分区，并尽可能完成关键分区全量备份。
>
> 如果原厂 Bootloader 限制在常规模式下直接刷写分区，请通过 `fastbootd` 或高通 9008 下载模式写入构建镜像（默认位于 `output/target/product/sm8750/lenovo-tb522/nosb_debug/images/uefi_tb522_nosb_v4.img`）。
>
> 若已刷入本软件且希望保留尾随的 Android 内核，请在本 Fastboot 内使用 `fastboot flash pabl_fb <pabl_fb.img>`；在本 Fastboot 内 `fastboot flash boot` 会自动保护前段并重定向到尾随内核区，如需恢复原厂完整镜像，请使用 `fastboot flash raw_boot`。

方式一：通过 `fastbootd` 首次刷入

```powershell
adb reboot fastboot
fastboot flash boot output/target/product/sm8750/lenovo-tb522/nosb_debug/images/uefi_tb522_nosb_v4.img
```

方式二：在本 Fastboot（PABL-FB）内更新、刷入内核或恢复原厂

1. 就地更新 PABL-FB（保留尾随 Android 内核；支持 `_a` / `_b` / `_ab` 后缀）：

```powershell
fastboot flash pabl_fb <pabl_fb.img>
```

2. 刷入尾随 Android / Linux 内核并启动：

```powershell
fastboot flash kernel_boot <boot.img>
fastboot oem boot-android
```

3. 恢复原厂引导镜像（在还原完整原厂签名镜像前切勿回锁 Bootloader）：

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
- [构建、校验、目录结构与刷入指南](docs/build-and-flashing.md)：仓库结构、WSL2 编译校验流程、多设备发布打包与多种刷入方式详解。
