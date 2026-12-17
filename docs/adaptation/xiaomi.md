# 小米（Xiaomi）设备适配速查

[返回 README](../../README.md) | [平台适配与底层补丁](../platform-adaptation.md)

本文档汇总高通平台小米设备的 PABL-FB 适配要点、首款建档机型 Xiaomi 15 Pro（`sm8750/xiaomi-haotian`）的硬件规格、内存窗口、Post-ABL DXE 兼容性补丁细节与待实机验证清单。

## 已建档机型

- `sm8750/xiaomi-haotian`（Xiaomi 15 Pro / `haotian` / 内部代号 `O2`，SM8750 / `PakalaPkg`）：基于 HyperOS `OS3.0.3.0.WOBCNXM`（Android 16）提取固件构建并在 HyperOS 4（`OS4.0.5.0.XOBCN`）真机上完成实测验证。已通过 PABL-FB 启动、NO_AVB 内核引导（集成 `OemPlatformLibXiaomi` 厂商扩展）、FBE 用户数据解密，以及在保留用户数据的前提下自由切换有 PABL 与无 PABL 状态。具备 `1440x3200` LTPO CMD 模式屏幕适配、`HWFence Shmem` 内存隔离、8 个 Post-ABL DXE 二进制补丁（含 `EXFG` 只读 I2C 外置电量计支持）与 BootImg v4 输出。

## 硬件与固件基线（Xiaomi 15 Pro / `haotian`）

- 机型 / 代号 / 型号：Xiaomi 15 Pro / `haotian` / `24101PNB7C` / `2410DPN6CC`（`O2`）
- SoC / 平台：Qualcomm SM8750（`Pakala`）
- 显示面板：`1440x3200` LTPO Single-DSI Command-Mode OLED（`Panel_O2_42_02_0a_ltpo_dsc_cmd.xml` 与 `sprconfig_o2_42_02_0a_dsc_cmd.xml`，启用 `DSIEnableAutoRefresh` 与 DSC 1.2）
- 引导分区布局：LUN4 上的 `boot_a`/`boot_b`（96 MiB）承载内核、`init_boot_a`/`init_boot_b`（8 MiB）承载通用 GKI ramdisk、`vendor_boot_a`/`vendor_boot_b`（96 MiB）与 `dtbo_a` 承载厂商 ramdisk 与设备树；原厂固件包包含 `logfs`（8 MiB）与 `misc`（4 MiB）分区
- BootImg 与厂商库：Android Boot Image v4（`pagesize=4096`，`uefi_haotian_nosb_v4.img`），绑定 `OemPlatformLibXiaomi.inf`（全部联想私有 `PcdOemLenovo*` 与 `PcdOemReportWifiOnlyNoImei` 保持 `FALSE`，启用 Xiaomi NO_AVB 一阶段 `init` 补丁扩展，并将进入 PABL-FB 的快捷键从 `Vol Down` 覆盖为同时按住 `Vol Up + Vol Down`）
- 字体驱动回退：`haotian` 原厂 `uefi.elf` 未打包 `FontDxe`（`ed15ffd5-bc96-4107-9118-95366600188e`），而 PABL-FB Fastboot 菜单在 `1440x3200` 分辨率下需要 `SYSFONT_3x` 等缩放位图字体包；因此从 `nubia-rm10` 复用高通 SM8750 通用纯 HII 字体驱动 `FontDxe`（仅依赖 `HiiString` / `HiiDatabase` / `HiiConfigRouting`，不访问任何硬件寄存器）

## 内存映射与 `HWFence Shmem` 隔离

`PlatformMemoryMapLib` 对齐 `haotian` 原厂 `xbl_config.elf` 设备树布局，并结合 `vendor_boot.img` 内核 DTB `/reserved-memory` 做了以下保护性调整：

| 区域名称 | 起始地址 / 大小 | 说明 |
| --- | --- | --- |
| `Global SYNC` | `0x82600000`（`0x00100000`） | 全局同步保留区 |
| `Display Demura` | `0xA3500000`（`0x02C80000`） | 显示 Demura 保留区（同时覆盖原厂 DTB `ramoops-region` `0xA3500000..0xA3900000`） |
| `FD Reserved I` | `0xA7000000`（`0x00400000`） | 原厂 UEFI 固件描述符加载区（XBLCore TE 位于 `0xA7001F38`，`SecProtocolFinderLib` 解析 `SchedIntf`=`0xA703CE48`、`SecDtb`=`0xA703C0E8`） |
| `DBI Dump` | `0xB81C0000`（`0x05770000`） | DBI 异常转储保留区 |
| `DXE Heap` | `0xBD930000`（`0x174D0000`） | 截断在 `0xD4E00000` 之前，避开原厂 DTB `hwfence-shmem` 保留窗口 |
| `HWFence Shmem` | `0xD4E00000`（`0x00300000`） | 保护原厂 DTB `/reserved-memory/hwfence-shmem`（`0xD4E23000..0xD5100000`）免受 DXE 堆写入 |
| `Kernel Log` | `0xF3000000`（`0x00200000`） | 热重启 UEFI 环形日志与按需 Linux `ramoops` 窗口（位于原厂 `trust_ui_vm_region@f3800000` 下方空闲区间） |
| `Display Reserved` | `0xFC800000`（`0x02B00000`） | 显示帧缓冲保留区 |
| `UEFI FD` | `0xFF300000`（`0x00400000`） | PABL-FB UEFI 固件加载区 |

`PlatformConfigurationMapLib` 中的 `DloadCookieAddr`（`0x01FD9000`）与 `DRAM_CLK_PERIOD_ADDR`（`0x240BA050`）已与 `haotian` 原厂 `xbl_config.elf` 核对一致，同时关闭了多线程 FV 解压与零售自动刷写 `logfs` 等 Post-ABL 不兼容开关。

## 小米厂商扩展（`OemPlatformLibXiaomi`）与 HyperOS 4 NO_AVB 适配

HyperOS 4（如 `OS4.0.5.0.XOBCN`）一阶段 `/init`（或 KSU-LKM 下的 `/init.real`）在 `android::fs_mgr::ReadDefaultFstab()` 内联的 `InjectMiProductMountEntries` 中会对 `/mnt/vendor/mi_product` 动态注入 `ext4` 与 `erofs` 两个硬编码挂载项，并显式写入 `fs_mgr_flags |= 0x0004D401`（其中 bit 14 `0x4000` 为 `avb` 标志，且绑定 `vbmeta_partition = "vbmeta"`）。在 TrailingBoot NO_AVB 模式下，`vbmeta_a` 仅保留紧凑摘要或置空而不具备完整 AVB 描述符，`FirstStageMount::InitDevices()` 会因检测到该硬编码 `avb` 位而轮询 `vbmeta_a` 并触发 `BlockDevInitializer::InitDevices` 超时崩溃。

`sm8750/xiaomi-haotian` 绑定的 `OemPlatformLibXiaomi` 在 `BootLinux` 触发 `ShouldStripFirstStageAvb()` 时，通过 `OemPlatformPatchFirstStageInit()` 对内存中的一阶段 `init` / `init.real` ELF 镜像执行按需特征扫描与热补丁：

- 仅当 ELF 中存在 `"InjectMiProductMountEntries"` 符号特征串时才启用扫描（HyperOS 3 不触发，安全跳过）。
- 匹配装载 `0x0004D401` 的 AArch64 指令对（`MOVZ Wd, #0xD401` + `MOVK Wd, #0x4, LSL #16` 及其反序形式），将低 16 位立即数改写为 `0x9401`（即 `0x0004D401 -> 0x00049401`），精准清除 bit 14 `avb` 标志位并保留其余标志（`wait`、`first_stage_mount`、`slotselect`、`logical`、`nofail`）。

### PABL-FB 专用快捷键覆写（`Vol Up + Vol Down`）

小米设备原厂 ABL 将单按 `Vol Down` 固定分配给原厂 Fastboot、单按 `Vol Up` 分配给原厂 Recovery，若沿用通用 `SCAN_DOWN` 快捷键会在按键阶段直接与原厂 ABL 快捷键冲突。`OemPlatformLibXiaomi` 通过 `OemPlatformGetFastbootHotkey()` 将 `LinuxLoader` 判定进入 PABL-FB 菜单的快捷键覆写为 `SCAN_ESC`（`0x17`）：

- 依据 `haotian` 原厂 `ButtonsDxe.efi` 键码映射（`ConvertEfiKeyCode`），同时按住音量上与音量下（`VOL+` + `VOL-`）时驱动输出 `ScanCode = 0x17`（`SCAN_ESC`）。
- 正常开机或重启过程中，在原厂 ABL 移交至 Post-ABL UEFI 后同时按住 `Vol Up + Vol Down`，即可拦截并进入 PABL-FB Fastboot 菜单（包括从 Recovery 接力或默认目标为 Android / UEFI ESP 时）。
- `MenuKeysDetection` 对 `SCAN_ESC` 不执行任何菜单移动或确认动作，同时 `GetKeyPress()` 在读取后立即重置按键缓冲，不会导致进入菜单后误触发操作。

## Post-ABL DXE 二进制兼容性补丁（共 8 个驱动）

针对 `haotian` 原厂 `uefi.elf` 提取的二进制驱动实施了以下 Post-ABL 兼容性补丁（按常规不加载 `GlinkDxe`）：

- `ClockDxe.efi`（`@0x040E4 -> 13000014`）：跳过 `Clock_DriverInit` 末尾的 SM8750 CESTA 重初始化循环，保留原厂 ABL 建立的显示时钟与 DSI Auto-Refresh 状态。
- `SPMIDxe.efi`（`@0x0157C -> 00008052c0035fd6`、`@0x02DC0 -> 00008052c0035fd6`）：拦截 SPMI 写路径并跳过 Post-ABL 二次初始化。
- `QcomWDogDxe.efi`（`@0x02450 -> 00008052c0035fd6`）：跳过二次看门狗初始化。
- `UFSDxe.efi`（`@0x0AFA8 -> 210080d2fe050094`、`@0x1201C -> e00313aa0100805254fcff9703000014`、`@0x1BC94 -> 00008052c0035fd6`）：保留原厂 ABL 初始化好的 UFS 控制器状态并跳过二次 IOMMU 配置。
- `UsbConfigDxe.efi`（`@0x03FE4 -> 6e000014`、`@0x04BF8 -> 09000014`）：跳过二次 USB IOMMU 绑定并在 `ExitBootServices` 时保留 USB0 控制器状态。
- `EXFG.efi`（`@0x01828 -> 0b000014`）：在 `ExFg_Init` 中强制跳过 `cp_i2c_init` 电荷泵 I2C 写初始化序列，使小米外置电量计驱动仅执行只读 I2C 遥测查询（加载于 `APRIORI.inc` 中 `I2CDxe` 之后、`SPMIDxe` 之前）。
- `PmicDxe.efi`（`@0x15DAC -> 00008052c0035fd6`、`@0x1F894 -> 00008052c0035fd6`、`@0x17350` 176 字节 AArch64 跳板）：跳过 `pm_post_pmic_initialization` 并对 SPMI 长写包装函数实施写保护；同时将 `pm_chg_get_vbatt` 底层实现重定向为按需通过 `gBS->LocateProtocol` 获取只读 `EXFG` 协议（`0a6063f5-8fea-4c48-9143-911c2a8e7eb6`）并调用 `EFI_GetOneVbat` 读取真实电池电压。
- `QcomChargerDxeLA.efi`（`@0x0DDB8 -> e0031faa`、`@0x0DDC0 -> 22038052`）：跳过依赖 SPMI 写的 `BATT_THERM` ADC 温度查询并固定返回 `25` °C，使 `ChargerExDxe` 在只读 PMIC 环境下为 Fastboot UI 与低电量刷机阈值保护提供实时电池电压查询。

> [!CAUTION]
> **未经对目标版本原厂固件逆向验证前，严禁跨版本或跨机型直接套用 `SPMIDxe`、`PmicDxe`、`EXFG` 或 `QcomChargerDxeLA` 二进制补丁偏移；错误的 PMIC / SPMI 寄存器或 I2C 电荷泵写操作可能导致供电异常甚至永久损坏设备硬件。**
>
> 由于 `QcomChargerDxeLA.efi` 的 `BATT_THERM` 温度采样已被补丁替换为恒定返回 `25` °C，Post-ABL UEFI / Fastboot 运行期间软件层无法感知真实电池温度，UEFI 阶段的软件过温与低温充电保护处于失效状态。**严禁在高温、低温、散热不良或无人值守状态下长时间停留在 Post-ABL UEFI / Fastboot 界面连接电源或充电，否则可能因电池异常发热引发鼓包、热失控起火、永久损坏硬件甚至造成人身伤害事故**（引导进入操作系统内核或重启回原厂 ABL 后将恢复由各自驱动接管温控）。
>
> **在完成原厂完整分区备份、且确认已刷回目标系统版本对应的完整原厂签名镜像之前，严禁执行 Bootloader 回锁操作（如 `fastboot oem lock` / `flash_all_lock`），否则将导致不可逆的启动失败或设备变砖。**

## 试机验证与分区备份建议

1. 备份关键原厂分区：在任何刷写操作前，先通过 `adb`（root）或 9008 模式完整备份 `boot_a`/`boot_b`、`init_boot_a`/`init_boot_b`、`vendor_boot_a`/`vendor_boot_b`、`dtbo_a`/`dtbo_b`、`vbmeta_a`/`vbmeta_b`、`vbmeta_system_a`/`vbmeta_system_b`、`persist`、`modemst1`、`modemst2`、`fsg`、`fsc` 与 `devinfo`。
2. 优先非破坏性内存引导：在已解锁 Bootloader 的 Xiaomi 15 Pro 上进入原厂 Fastboot 后，优先使用以下命令从内存试启动 PABL-FB（不改写物理 `boot` 分区）：

```powershell
fastboot boot output/target/product/sm8750/xiaomi-haotian/nosb_debug/images/uefi_haotian_nosb_v4.img
```

3. Android OTA Bridge（`android_ota`）说明：当 `/data/adb/pabl_ota/config.conf` 保持 `gpt_holes=auto`（或显式设为 `gpt_holes=haotian`）时，`pabld` 会按 `ro.product.device = haotian` / `ro.product.model = 2410DPN6CC` 自动启用内置 `haotian` 三洞 LUN4 影子预设（`vbmeta_a`: LBA `164998..165029` / 32 sectors，`pvmfw_a`: LBA `244822..245077` / 256 sectors，`pvmfw_b`: LBA `482444..482699` / 256 sectors），解决 NO_AVB 去除 `vbmeta_a`/`pvmfw_a`/`pvmfw_b` 后 `update_engine` 报错缺少分区的问题，并动态解析 `/dev/block/bootdevice/by-name`；同时针对 HyperOS 4 的 `update_engine_lazy` 懒加载服务架构与 KernelSU `ksu` 域权限，模块自动识别 `update_engine_lazy` / `update_engine_resident` 并通过 `LazyServiceRegistrar::forcePersist(true)` 保持私有命名空间钩子常驻，避免无客户端自动退出导致丢失影子设备。若无需钉住无校验 `abl`/`xbl`，建议将 `pinned_partitions` 设为 `none`，仅保留 `TrailingBoot`、`flash-pabl` 与 `init_boot` 自动修补。

## 实机验证记录

已实机验证项目（Xiaomi 15 Pro / HyperOS `OS4.0.5.0.XOBCN`）：

- PABL-FB 菜单引导与画面输出：`Panel_O2_42_02_0a_ltpo_dsc_cmd.xml` Command-Mode Auto-Refresh、`SimpleFbDxe` 显示刷新、`logfs` 日志留存与 `KeyMint` NO_AVB 4 步状态注入（`Color=0, Unlocked=0, PkSrc=vbmeta_system_a`）均正常工作。
- NO_AVB 内核引导通过：通过 `OemPlatformLibXiaomi` 清除 `InjectMiProductMountEntries` 的硬编码 `avb` 位（`0x0004D401 -> 0x00049401`），Android 一阶段与二阶段成功挂载并启动进入系统。
- FBE 用户数据解密通过：`NoAVB KeyMint` 与原厂 KeyMint 上下文对齐，用户空间 `/data` 解密正常。
- 有/无 PABL 无损自由切换：实机验证在刷入 PABL-FB（NO_AVB / TrailingBoot）与恢复原厂无 PABL 引导之间可自由往返切换，全程不丢失用户数据（操作前仍建议自行备份个人重要数据）。

待进一步细测项目：

- `EXFG` 只读 `EFI_GetOneVbat` 经 `PmicDxe` 跳板在 Fastboot 菜单中上报的实时电池电压长期精度及 `UFS` / `USB` 在 Post-ABL 下的热插拔与高速传输稳定性。
- 按键驱动（`ButtonsDxe` 音量上下键与电源键）响应、`Vol Up + Vol Down`（`SCAN_ESC`）冷启动/重启进入 PABL-FB 快捷键实机触发时机，及 `PM_PON_SOFT_SPARE(0x7148)` 定向重启标志兼容性细节。

## 构建与校验命令

```bash
bash scripts/build.sh --device sm8750/xiaomi-haotian
```

```powershell
python scripts\verify_rebuilt_images.py --device-spec sm8750/xiaomi-haotian
```
