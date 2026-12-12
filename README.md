# Lenovo TB522FU (Y900 13" / mojito) 自编译 EDK2 Fastboot UEFI

面向联想 Legion Tab Y900 13 英寸（`TB522FU` / `mojito`）的自编译 Project Mu / EDK2 UEFI 引导程序项目，基于 `Project-Aloha/mu_aloha_platforms` 构建，提供图形化 Fastboot 菜单、UEFI ESP 系统引导以及面向高级玩家的分区导出与调试能力。

> [!CAUTION]
> 本项目仍处于早期实验阶段（Alpha）。已知局限与近期已修复项目请见 [TODO.md](TODO.md)。
>
> 电池温控安全警告：受自编译 UEFI 阶段的电源芯片只读写保护限制，当前引导环境（包括本项目的 Fastboot 菜单及退出引导前的 UEFI 阶段）无法读取真实电池温度，电池温度读数恒定返回 25 °C，UEFI 阶段的软件过温与低温充电保护不会触发。请勿在高温、低温、散热受阻或无人看管的情况下长时间停留在 Fastboot / UEFI 界面连接电源或充电，以免电池过热、鼓包、起火损坏设备或造成人身伤害（进入操作系统或回到原厂引导后不受此限制）。

## 支持设备

- 机型与代号：Lenovo Legion Tab Y900 13" / `TB522FU`（`mojito`）
- 处理器平台：Qualcomm Snapdragon 8 Elite / SM8750（`Pakala`）
- 内存与存储：12 GB LPDDR5X + UFS
- 显示分辨率：3840x2560 高清液晶屏（带自适应大字号日志显示）
- 引导镜像格式：Android Boot Image v4

## 主要功能

- 图形化 Fastboot 菜单与三目标切换：支持在停留 Fastboot 菜单、UEFI ESP 引导以及持久化尾随 Android 内核之间切换默认启动项，支持按住音量减、菜单项或命令行进入指定目标，并在菜单内直接展示设备序列号、区域锁信息及动态刷新的电池电压与关键电量阈值状态，提供一键重启至原厂 ABL Fastboot 或高通 9008（EDL）模式的入口。
- 原生体验的 USB Fastboot 与设备信息：在 Windows 中识别为标准 `Android Bootloader Interface`，支持只读查询解锁状态、联想设备 GSN / PSN 序列号、区域锁状态（RPMB 与 `oemowninfo` 区域信息）、电池实时电压及闪存电量校验状态、各分区回滚索引，并支持冷重启回到原厂 ABL Fastboot 或暖重启进入 EDL（9008）模式。
- 分区导出与排障命令：支持通过 `fastboot fetch` 导出设备上的物理分区，并提供用于排障的易失性解锁门控开关（重启即失效）。
- 防意外切槽与自动日志留存：启动时自动维护当前 A/B 槽位健康状态，防止多次重启后被动切槽；同时自动把启动与内核异常日志留存到内置日志分区，方便事后导出排查。
- 持久化尾随 Android 引导与内核刷写：在无 `vbmeta` 槽位下既支持 `fastboot boot` 临时引导，也支持通过 `fastboot flash kernel_boot` 将 Android 内核镜像持久化写入当前启动槽位尾随空间并直接拉起完整系统，同时对齐硬件密钥服务与安全启动状态。

## 快速开始（刷入）

> [!IMPORTANT]
> 操作前必须先备份原厂 `boot` 分区。如有可能，进行全分区备份。
>
> 本设备原厂 Bootloader 不支持 `fastboot boot` 临时引导命令，且在常规 Fastboot 模式下屏蔽了 `fastboot flash` 写入。因此必须通过 `fastbootd` 或 EDL 刷入 `output/uefi_tb522_nosb_v4.img`。
>
> 也可以在本 Fastboot 内直接 `flash boot`。

方式一：通过 `fastbootd` 刷入

```powershell
adb reboot fastboot
fastboot flash boot output/uefi_tb522_nosb_v4.img
```

方式二：通过 EDL（9008）刷入

进入高通 9008 下载模式后，使用联想官方支持的 EDL 刷机工具将 `output/uefi_tb522_nosb_v4.img` 写入当前活动槽位的 `boot_a` 或 `boot_b` 分区即可。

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
- [Fastboot 扩展命令与安全门控](docs/fastboot-commands.md)：`fastboot fetch` 分区导出、`oem allow-dangerous-commands` / `oem allow-rpmb-operations` 易失性开关、`oem clearindex` 回滚索引清零、`oem toggle-region` 区域切换、`oem toggle-log-display` 屏幕日志开关、`oem reboot-edl` 以及只读电池电量、RPMB 区域锁与回滚索引查询速查。
- [日志持久化与排障](docs/logging-and-troubleshooting.md)：保留内存窗口、`logfs` 目录布局、接力刷盘时机与日志导出方式。
- [构建、校验、目录结构与刷入指南](docs/build-and-flashing.md)：仓库结构、WSL2 编译校验流程与多种刷入方式详解。
- [TODO.md](TODO.md)：当前阶段开发进度与已解决问题记录。
