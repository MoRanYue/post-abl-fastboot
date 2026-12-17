# 重启方式矩阵

[返回 README](../README.md)

本文档按当前持久化的 `Primary Boot OS`（`PABL-FB` / `Android` / `UEFI ESP`）分别列出各运行模式之间的切换与重启方式（暂不考虑 A/B 切槽场景）。表格中每一行代表当前所处模式，每一列代表目标模式。

通用前提与说明：

- 硬件组合键：原厂进入 `Bootloader` 为 `Power + Vol Up`（小米设备原厂 Fastboot 为 `Vol Down`），原厂进入 `Recovery` 为 `Power + Vol Up + Vol Down`（小米设备原厂 Recovery 为 `Vol Up`）；设备启动后保持按住 `Vol Down` 可稳定拦截并进入 `PABL-FB`（小米设备如 `sm8750/xiaomi-haotian` 改用同时按住 `Vol Up + Vol Down`，对应 `SCAN_ESC`，避免与原厂 ABL Fastboot 快捷键冲突）。
- 涉及 `fastboot reboot fastboot` 均需要较高版本的 `platform-tools`。
- 在 Android 系统内安装并运行 `pabl_ota_bridge` 时，`pabld` 会通过 `/dev/kmsg`（`init: Received sys.powerctl='reboot,pabl'`）与属性监听（`sys.shutdown.requested=1pabl`）实时拦截重启目标 `pabl`（`adb reboot pabl`、`adb shell reboot pabl`、`adb shell svc power reboot pabl` 均适用），在校验当前活动槽存在 `PABL-FB` 后写入 `misc+0x1000` 一次性标志并重启直达 `PABL-FB`（Recovery / FastbootD 下 `pabld` 未运行，不支持该拦截）。
- 从 `UEFI ESP` 命令行直达的用法暂未纳入本矩阵；从 `PABL-FB` 触发主菜单 `START`、`fastboot continue`、`fastboot oem boot-android`、`fastboot oem boot-recovery` 均为当前生命周期直接引导，无需额外冷重启；进入 `Reboot >` 二级菜单选择任意目标（`PABL-FB`、`Bootloader`、`Recovery`、`FastbootD`、`Android`、`ESP`、`EDL`、`Power Off`）均执行冷重启（其中 `EDL` 为平台特定暖复位，`Power Off` 为关机）。
- 有关各扩展命令的参数与安全门控细节，请参阅 [Fastboot 扩展命令与安全门控](fastboot-commands.md) 与 [启动流程、菜单与分区状态管理](boot-and-partition-management.md)。

## Primary Boot OS = PABL-FB（`primary-boot-os: fastboot`）

| 当前 \ 目标 | Android | FastbootD | Recovery | Bootloader | PABL-FB | UEFI ESP | EDL | Power Off |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Android | 先 `adb reboot` 进 `PABL-FB`，再选 `Reboot > Android` / `oem boot-android` | `adb reboot fastboot` | `adb reboot recovery` | `adb reboot bootloader` | 系统重启 / `adb reboot` | 先 `adb reboot` 进 `PABL-FB`，再选 `Reboot > ESP` | `adb reboot edl`（若不可用则经 `PABL-FB`） | 系统关机 / `adb shell reboot -p` |
| FastbootD | 先 `fastboot reboot` 进 `PABL-FB`，再进 Android | `fastboot reboot fastboot` | `fastboot reboot recovery` / 菜单 `Enter recovery` | `fastboot reboot bootloader` / 菜单 `Reboot to bootloader` | `fastboot reboot` / 菜单 `Reboot system now` | 先 `fastboot reboot` 进 `PABL-FB`，再选 `Reboot > ESP` | 经 `PABL-FB` | 菜单 `Power off` |
| Recovery | 先选 `Reboot system now` 进 `PABL-FB`，再进 Android | 菜单 `Enter fastboot` / `adb reboot fastboot` | `adb reboot recovery` / 重启按 `Power + Vol Up + Vol Down` | 菜单 `Reboot to bootloader` / `adb reboot bootloader` | 菜单 `Reboot system now` / `adb reboot` | 先选 `Reboot system now` 进 `PABL-FB`，再选 `Reboot > ESP` | 经 `PABL-FB`（或 Recovery 内 `adb reboot edl`） | 菜单 `Power off` |
| Bootloader | 先 `START` / `fastboot reboot` 进 `PABL-FB`，再进 Android | `fastboot reboot fastboot` | `fastboot reboot recovery` / 菜单 `Recovery mode` | `fastboot reboot bootloader` / 菜单 `Restart bootloader` | 菜单 `START` / `fastboot reboot` / `fastboot continue` | 先 `START` / `fastboot reboot` 进 `PABL-FB`，再选 `Reboot > ESP` | 经 `PABL-FB` | 菜单 `Power off` |
| PABL-FB | 菜单 `Reboot > Android` / `fastboot oem boot-android` | 菜单 `Reboot > FastbootD` / `fastboot reboot fastboot` | 菜单 `Reboot > Recovery` / `fastboot oem boot-recovery` / `fastboot reboot recovery` | 菜单 `Reboot > Bootloader` / `fastboot reboot bootloader` | 菜单 `Reboot > PABL-FB` / `fastboot oem reboot-post-abl` / `fastboot reboot` | 菜单 `Reboot > ESP` | 菜单 `Reboot > EDL` / `fastboot oem reboot-edl` | 菜单 `Reboot > Power Off` |
| UEFI ESP | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 |
| EDL | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | — | QCom 9008 XML 指令 |
| Power Off | 按 `Power` 进 `PABL-FB` 后选 `Reboot > Android` | 先进 `Recovery` 选 `Enter fastboot`（或经 `Bootloader`/`PABL-FB`） | `Power + Vol Up + Vol Down` | `Power + Vol Up` | 短按 `Power`（或启动后按住 `Vol Down`） | 按 `Power` 进 `PABL-FB` 后选 `Reboot > ESP` | 经 `PABL-FB` 选 `Reboot > EDL` | — |

## Primary Boot OS = Android（`primary-boot-os: android`）

| 当前 \ 目标 | Android | FastbootD | Recovery | Bootloader | PABL-FB | UEFI ESP | EDL | Power Off |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Android | 系统重启 / `adb reboot` | `adb reboot fastboot` | `adb reboot recovery` | `adb reboot bootloader` | `adb reboot pabl` / 重启后保持按住 `Vol Down` / WebUI `Reboot to PABL-FB` / `pabld reboot-pabl` | `adb reboot pabl`（或按住 `Vol Down` / WebUI / `pabld reboot-pabl`）进 `PABL-FB`，再选 `Reboot > ESP` | `adb reboot edl`（若不可用则经 `PABL-FB`） | 系统关机 / `adb shell reboot -p` |
| FastbootD | `fastboot reboot` / 菜单 `Reboot system now` | `fastboot reboot fastboot` | `fastboot reboot recovery` / 菜单 `Enter recovery` | `fastboot reboot bootloader` / 菜单 `Reboot to bootloader` | 重启后保持按住 `Vol Down` | 重启按住 `Vol Down` 进 `PABL-FB`，再选 `Reboot > ESP` | 经 `PABL-FB` | 菜单 `Power off` |
| Recovery | 菜单 `Reboot system now` / `adb reboot` | 菜单 `Enter fastboot` / `adb reboot fastboot` | `adb reboot recovery` / 重启按 `Power + Vol Up + Vol Down` | 菜单 `Reboot to bootloader` / `adb reboot bootloader` | 重启后保持按住 `Vol Down` | 重启按住 `Vol Down` 进 `PABL-FB`，再选 `Reboot > ESP` | 经 `PABL-FB`（或 Recovery 内 `adb reboot edl`） | 菜单 `Power off` |
| Bootloader | 菜单 `START` / `fastboot reboot` / `fastboot continue` | `fastboot reboot fastboot` | `fastboot reboot recovery` / 菜单 `Recovery mode` | `fastboot reboot bootloader` / 菜单 `Restart bootloader` | `START` / `fastboot reboot` 后保持按住 `Vol Down` | 重启按住 `Vol Down` 进 `PABL-FB`，再选 `Reboot > ESP` | 经 `PABL-FB` | 菜单 `Power off` |
| PABL-FB | 菜单 `START` / `Reboot > Android` / `fastboot continue` / `fastboot reboot` / `fastboot oem boot-android` | 菜单 `Reboot > FastbootD` / `fastboot reboot fastboot` | 菜单 `Reboot > Recovery` / `fastboot oem boot-recovery` / `fastboot reboot recovery` | 菜单 `Reboot > Bootloader` / `fastboot reboot bootloader` | 菜单 `Reboot > PABL-FB` / `fastboot oem reboot-post-abl` | 菜单 `Reboot > ESP` | 菜单 `Reboot > EDL` / `fastboot oem reboot-edl` | 菜单 `Reboot > Power Off` |
| UEFI ESP | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 |
| EDL | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | — | QCom 9008 XML 指令 |
| Power Off | 短按 `Power` | 先进 `Recovery` 选 `Enter fastboot`（或经 `Bootloader`/`PABL-FB`） | `Power + Vol Up + Vol Down` | `Power + Vol Up` | 开机后保持按住 `Vol Down` | 开机按住 `Vol Down` 进 `PABL-FB`，再选 `Reboot > ESP` | 经 `PABL-FB` 选 `Reboot > EDL` | — |

## Primary Boot OS = UEFI ESP（`primary-boot-os: esp`）

| 当前 \ 目标 | Android | FastbootD | Recovery | Bootloader | PABL-FB | UEFI ESP | EDL | Power Off |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Android | `adb reboot pabl`（或按住 `Vol Down` / WebUI / `pabld reboot-pabl`）进 `PABL-FB`，再选 `Reboot > Android` | `adb reboot fastboot` | `adb reboot recovery` | `adb reboot bootloader` | `adb reboot pabl` / 重启后保持按住 `Vol Down` / WebUI `Reboot to PABL-FB` / `pabld reboot-pabl` | 系统重启 / `adb reboot` | `adb reboot edl`（若不可用则经 `PABL-FB`） | 系统关机 / `adb shell reboot -p` |
| FastbootD | 重启按住 `Vol Down` 进 `PABL-FB`，再选 `Reboot > Android` | `fastboot reboot fastboot` | `fastboot reboot recovery` / 菜单 `Enter recovery` | `fastboot reboot bootloader` / 菜单 `Reboot to bootloader` | 重启后保持按住 `Vol Down` | `fastboot reboot` / 菜单 `Reboot system now` | 经 `PABL-FB` | 菜单 `Power off` |
| Recovery | 重启按住 `Vol Down` 进 `PABL-FB`，再选 `Reboot > Android` | 菜单 `Enter fastboot` / `adb reboot fastboot` | `adb reboot recovery` / 重启按 `Power + Vol Up + Vol Down` | 菜单 `Reboot to bootloader` / `adb reboot bootloader` | 重启后保持按住 `Vol Down` | 菜单 `Reboot system now` / `adb reboot` | 经 `PABL-FB`（或 Recovery 内 `adb reboot edl`） | 菜单 `Power off` |
| Bootloader | 重启按住 `Vol Down` 进 `PABL-FB`，再选 `Reboot > Android` | `fastboot reboot fastboot` | `fastboot reboot recovery` / 菜单 `Recovery mode` | `fastboot reboot bootloader` / 菜单 `Restart bootloader` | `START` / `fastboot reboot` 后保持按住 `Vol Down` | 菜单 `START` / `fastboot reboot` / `fastboot continue` | 经 `PABL-FB` | 菜单 `Power off` |
| PABL-FB | 菜单 `Reboot > Android` / `fastboot oem boot-android` | 菜单 `Reboot > FastbootD` / `fastboot reboot fastboot` | 菜单 `Reboot > Recovery` / `fastboot oem boot-recovery` / `fastboot reboot recovery` | 菜单 `Reboot > Bootloader` / `fastboot reboot bootloader` | 菜单 `Reboot > PABL-FB` / `fastboot oem reboot-post-abl` | 菜单 `START` / `Reboot > ESP` / `fastboot continue` / `fastboot reboot` | 菜单 `Reboot > EDL` / `fastboot oem reboot-edl` | 菜单 `Reboot > Power Off` |
| UEFI ESP | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 | 受运行软件控制 |
| EDL | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | QCom 9008 XML 指令 | — | QCom 9008 XML 指令 |
| Power Off | 开机按住 `Vol Down` 进 `PABL-FB`，再选 `Reboot > Android` | 先进 `Recovery` 选 `Enter fastboot`（或经 `Bootloader`/`PABL-FB`） | `Power + Vol Up + Vol Down` | `Power + Vol Up` | 开机后保持按住 `Vol Down` | 短按 `Power` | 经 `PABL-FB` 选 `Reboot > EDL` | — |
