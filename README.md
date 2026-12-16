<p align="center">
  <img src="docs/assets/pabl-fb-logo.svg" alt="PABL-FB Logo" width="160" height="160">
</p>

# Post-ABL Fastboot (PABL-FB) for TB522FU

面向联想 Legion Tab Y900 13 英寸（`TB522FU` / `mojito`）的自编译 Project Mu / EDK2 UEFI 引导程序项目，基于 `Project-Aloha/mu_aloha_platforms` 构建，提供图形化 Fastboot 菜单、UEFI ESP 系统引导以及面向高级玩家的分区导出与调试能力。

> [!CAUTION]
> 本项目仍处于早期实验阶段（Alpha）。
>
> 电池温控安全警告：由于温控逻辑在本软件运行过程中尚未介入，请勿在高温、低温、散热受阻或无人看管的情况下长时间停留在 Fastboot / UEFI 界面连接电源或充电，以免电池过热、鼓包、起火损坏设备或造成人身伤害（进入操作系统或回到原厂引导后不受此限制）。

## 支持设备

- 机型与代号：Lenovo Legion Tab Y900 13" / `TB522FU`（`mojito`）
- 处理器平台：Qualcomm Snapdragon 8 Elite / SM8750（`Pakala`）
- 内存与存储：8/12/16 GB LPDDR5X + UFS
- 显示分辨率：3840x2560
- 引导镜像格式：Android Boot Image v4

## 主要功能

- 三引导目标：可在下列引导目标切换。
  - PABL-FB，方便排查故障或执行操作；
  - UEFI ESP
  - Android
  > [!tip]
  > 还支持按住音量减强制进入 PABL-FB、或者菜单项或命令行进入指定目标。参阅 [重启矩阵](/docs/reboot-matrix.md) 了解完整信息。
- 在菜单内直接展示设备序列号、尾随内核状态、合并后的地区一致性状态及动态刷新的电池电压与关键电量阈值状态
- 增强体验的 USB Fastboot 与设备信息：
  - 可查阅联想设备 GSN / PSN 序列号、构建版本号、主板类型等专有设备信息
  - 低电压禁止刷机并提供醒目警告
  - 小米风格的 `partition_ab` 刷入目标，使用一条命令刷写两个插槽
  - 支持按 UFS LUN 刷入分区表（`fastboot flash partition:<LUN>`，默认不擦除 LUN 数据）
  - 支持 `fastboot fetch`
  - 支持 `fastboot boot`
- 分区导出与排障命令：支持通过 `fastboot fetch` 导出设备上的物理分区
- NO_AVB 支持：在 NO_AVB 设备上支持下列高级用法（可能会很危险！）：
  - 使用 `fastboot boot` 或刷入 `kernel_boot` 分区以引导一个 ACK 内核
  - 使用 `fastboot oem rpmb-info` 查询 RPMB 状态、AVB 回滚索引与设备地区码
  - 使用 `fastboot oem clearindex` 清零回滚计数器
  - 使用 `fastboot oem toggle-region` 命令切换设备地区（未测试，评估风险后再使用！）
- 防意外切槽：启动时自动维护当前 A/B 槽位健康状态，防止多次重启后被动切槽
- 自动日志留存：自动把启动与内核异常日志留存到 `logfs` FAT12 日志分区，方便事后导出排查。
- 分级安全门控：常规 `flash`、`erase`、`boot`、`fetch`、`set_active` 与 `snapshot-update cancel` 默认放行；关键底层与校准分区以及单端 GPT 分区表写操作受标准 `flashing unlock_critical` 保护；RPMB 写操作通过 `oem allow-rpmb-operations` 易失开关单独门控
- 和 Android 内核共存：支持引导存放在同一分区内的内核、单独升级内核或 PABL-FB，并与原厂系统对齐底层加密密钥上下文，支持在原厂 Android 与 PABL-FB 之间双向保数据切换（即使 OTA 意外覆盖 PABL-FB 也可保留用户数据）。
- Virtual A/B 切槽保护与 OTA 兼容：自动保护待验证 OTA 槽位状态，并提供独立 KernelSU Android 端桥接模块（免 Hybrid Mount / MetaMount）以适配官方增量/全量 OTA。
- 更新检测、系统内刷入与启动画面联动：Android 桥接模块支持 `update.json` 自更新与多语言 WebUI（支持中英文切换）检查更新，可在系统内安全就地更新已部署 PABL-FB 的槽位、同步更新钉住版本以及一键重启进入 PABL-FB（保留原默认启动目标），同时在 PABL-FB 启动画面及 Fastboot 菜单提示可用更新。

## 快速开始（刷入）

> [!NOTE]
> 在同系统版本与安全补丁级别下，从原厂 Android 刷入本固件以及后续恢复完整原厂引导与分区表均已实机验证支持双向保留 `/data` 用户数据，即使系统更新覆盖了 PABL-FB 也不会导致数据丢失。
>
> 为稳妥起见，操作前仍建议自行备份重要个人数据。若设备上的 `/data` 此前曾由早期版本（尚未启用原厂公钥与完整密钥上下文对齐）的 PABL-FB 初始化，仍需备份并格式化迁移一次；此后即可与原厂系统无缝双向切换。恢复原厂分区表时，请确认当前活动槽位与目标系统版本所在槽位一致。

> [!IMPORTANT]
> 操作前必须先备份原厂 `boot` 分区。如有可能，进行全分区备份。
>
> 本设备原厂 Bootloader 不支持 `fastboot boot` 临时引导命令，且在常规 Fastboot 模式下屏蔽了 `fastboot flash` 写入。因此必须通过 `fastbootd` 或 EDL 刷入构建产物 `output/target/product/sm8750/lenovo-tb522/nosb_debug/images/uefi_tb522_nosb_v4.img`（若从 GitHub Release 下载，对应文件名为 `PABL-FB_TB522_<YYYYMMDD>.img`）。
>
> 如果你已经刷入过本软件且希望保留尾随的 Android 内核，请在本 Fastboot 内使用 `fastboot flash pabl_fb <pabl_fb.img>`；在本 Fastboot 内 `fastboot flash boot` 与 `fastboot erase boot` 会自动保护前段 PABL-FB 并重定向到尾随内核区，如需覆盖整分区或恢复原厂镜像，请使用 `fastboot flash raw_boot`。

方式一：通过 `fastbootd` 刷入

```powershell
adb reboot fastboot
fastboot flash boot output/target/product/sm8750/lenovo-tb522/nosb_debug/images/uefi_tb522_nosb_v4.img
```

方式二：通过 EDL（9008）刷入

进入高通 9008 下载模式后，使用联想官方支持的 EDL 刷机工具将 `output/target/product/sm8750/lenovo-tb522/nosb_debug/images/uefi_tb522_nosb_v4.img` 写入当前活动槽位的 `boot_a` 或 `boot_b` 分区即可。

方式三：在本 Fastboot（PABL-FB）内更新、刷入尾随内核或恢复原厂内核

1. 更新 PABL-FB（保留已刷入的尾随 Android 内核；支持 `_a` / `_b` / `_ab` 后缀）：

```powershell
fastboot flash pabl_fb output/target/product/sm8750/lenovo-tb522/nosb_debug/images/uefi_tb522_nosb_v4.img
```

2. 刷入尾随 Android / Linux 内核（支持 `_a` / `_b` / `_ab` 后缀；在本 Fastboot 内 `boot` 会自动重定向至 `kernel_boot` 尾随区以免误覆盖 PABL-FB）：

```powershell
fastboot flash kernel_boot <boot.img>
fastboot oem boot-android
```

3. 恢复原厂内核状态（使用 `raw_boot` 覆盖整个 `boot` 分区并移除 PABL-FB；在还原完整原厂签名镜像前切勿回锁 Bootloader）：

```powershell
fastboot flash raw_boot <stock_boot.img>
```

更多刷入方式与安全注意事项请查阅 [构建、校验、目录结构与刷入指南](docs/build-and-flashing.md)。

## 从源码构建

构建环境基于 WSL2 Ubuntu 22.04，在仓库根目录执行以下命令即可完成初始化、编译与校验：

```bash
bash scripts/setup_wsl_env.sh
bash scripts/build_pakala.sh
python3 scripts/verify_rebuilt_images.py
```

详细目录结构与增量编译参数请见 [构建、校验、目录结构与刷入指南](docs/build-and-flashing.md)。

## 详细文档

项目的所有底层技术细节、命令用法与编译刷入说明已按类别整理至 `docs/` 目录：

- [平台适配与底层补丁](docs/platform-adaptation.md)：12 GB 内存映射、高分屏帧缓冲适配与 Post-ABL DXE 驱动兼容性补丁说明。
- [启动流程、菜单与分区状态管理](docs/boot-and-partition-management.md)：BDS 启动链路、PMIC 定向重启、`misc` 持久化标志、VerifiedBoot/GSN/PSN 读取与 A/B 槽位保护。
- [重启方式矩阵](docs/reboot-matrix.md)：按默认启动目标（PABL-FB / Android / UEFI ESP）拆分的各模式间切换与重启速查表。
- [NO_AVB 场景下的 Android 引导实现与限制](docs/android-no-avb-boot.md)：无 `vbmeta` 槽位下通过 `fastboot boot` 拉起 Android、对齐 `green` / `locked` 状态的实现链路与已知限制说明。
- [Android 层 OTA 兼容与自动迁移方案](docs/android-ota-bridge.md)：基于统一三洞分区表、无损尾随内核格式与免 MetaMount 瞬态注入的系统更新桥接及自动迁移指引。
- [Fastboot 扩展命令与安全门控](docs/fastboot-commands.md)：`fastboot fetch` 分区导出、`fastboot flash partition:<LUN>` 分区表刷入、`flashing unlock_critical` 关键分区保护、`oem allow-rpmb-operations` 易失性开关、`oem clearindex` 回滚索引清零、`oem toggle-region` 区域切换、`oem toggle-log-display` 屏幕日志开关、`oem reboot-edl` 以及只读电池电量、RPMB 区域锁与回滚索引查询速查。
- [日志持久化与排障](docs/logging-and-troubleshooting.md)：保留内存窗口、`logfs` 目录布局、接力刷盘时机与日志导出方式。
- [构建、校验、目录结构与刷入指南](docs/build-and-flashing.md)：仓库结构、WSL2 编译校验流程与多种刷入方式详解。
