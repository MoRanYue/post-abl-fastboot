# 启动流程、菜单与分区状态管理

[返回 README](../README.md)

本文档说明 BDS 启动链路、Fastboot 菜单与默认系统切换、EDL 暖重启、`misc` 持久化标志、VerifiedBoot 状态读取、联想 GSN/PSN 标识以及 A/B 槽位重试计数保护的实现机制。

## BDS 与 Fastboot 菜单启动链路

BDS 阶段移除了多余的启动项，直接引导 `LinuxLoader.efi`，进入带有 `Boot to ESP`（`\EFI\BOOT\BOOTAA64.EFI`）选项的 Fastboot UI。

## 定向 `PM_PON_SOFT_SPARE`（`PMK8550 SDAM_2 0x7148`）写入

为使 `Reboot to ABL` 与 `fastboot reboot bootloader` 能够真正冷重启进入原厂 ABL Fastboot，实现采取了最小化定向写入策略：

- 保留 `SPMIDxe` / `PmicDxe` 启动期的全部 PMIC 写屏蔽补丁不动。
- 仅在 `ShutdownServices.c` 的 `RebootDevice()` 即将重启前，通过未修改的 `gQcomSpmiProtocolGuid`（`ReadLong` / `WriteLong`）按需写入 `PMK8550 SDAM_2` 地址 `0x7148`（仅操作 `bits[7:1]`，保留 `bit 0`）。
- 当执行 `NORMAL_MODE`（`Reboot to Post-ABL Fastboot` / `fastboot reboot`）且对应位域已清零时，不产生额外的 SPMI 写操作。

> [!CAUTION]
> **请勿移除启动期 PMIC 写屏蔽补丁或向未验证的 PMIC / SPMI 寄存器执行写操作，错误的电源管理寄存器写入可能导致供电异常或永久损坏设备硬件。**

## Reboot to EDL（`EfiResetPlatformSpecific` 暖重启进入高通 9008）

Fastboot APP 支持直接通过 UEFI 平台特定复位流程暖重启进入高通 9008（EDL）下载模式，且与联想 Android 侧策略保持一致，在锁定态与解锁态下均不设额外门控：

- 触发入口：在 Fastboot 菜单中选择 `Reboot to EDL`（`DrawUI.h` 中定义 `REBOOT_EDL`，由 `FastbootMenu.c` 呈现、`MenuKeysDetection.c` 分派），或在主机端执行 `fastboot oem reboot-edl`（`FastbootCmds.c` 中的 `CmdOemRebootEdl`，命令速查见 [Fastboot 扩展命令与安全门控](fastboot-commands.md)），两条路径统一调用 `RebootDevice(EMERGENCY_DLOAD)`。
- Fastboot 与 `ResetRuntimeDxe` 调用链路：
  - `ShutdownServices.c` 在 `RebootReason == EMERGENCY_DLOAD` 时跳过 `PM_PON_SOFT_SPARE`（`0x7148`）写入，等待未完成的刷写结束并将环形日志刷盘至 `logfs` 后，调用 `gRT->ResetSystem(EfiResetPlatformSpecific, EFI_SUCCESS, StrSize(L"EDL"), L"EDL")`。
  - 原厂 `ResetRuntimeDxe.efi` 匹配 `L"EDL"` 后，经 `UEFI Config Lib` 从 `PlatformConfigurationMapLib.c` 读取 `DloadCookieAddr`（`0x01FD9000`，对应 SM8750 `TCSR_BOOT_MISC_DETECT`），直接通过 `smc #0` 调用 `TZ_IO_ACCESS_WRITE_ID`（`0x02000502`）清除旧 dump 标志并写入 `0x1`（`bit 0`，EDL 模式标志），同时调用 `TZ_CONFIG_HW_FOR_RAM_DUMP_ID`（`0x02000109`，非调试机返回失败时仅记录日志而不中断流程）。
  - 随后 `ResetRuntimeDxe` 执行 `ExitBootServices()` 并发起暖重启 `SMC 0xC3000922`（若意外返回则拉低 `MPM_POWER_STATE_HOLD` 兜底）。
- Post-ABL 量产态 EL2 / EL3 放行机制：
  - 原厂 Hypervisor（EL2）快速透传白名单明确放行 `0x02000601`、`0x02000502`、`0x02000109` 与 `0x03000922`（对应 `0xC3000922`）。
  - TrustZone（EL3）IO 写白名单对 `0x01FD9000` 无条件放行，不依赖调试熔丝，也不受 Post-ABL Milestone 阻断；值过滤逻辑在量产态仅屏蔽 `0x10`（900E 完整转储）与 `0x20`（Minidump），完整保留 `bit 0`（`0x1` EDL）。
  - TrustZone 处理 `0x03000922` 时会校验 `([0x01FD9000] & 0x1) != 0`，校验通过后调用 `PSCI64 SYSTEM_RESET2`（`0xC4000012`，`reset_type = 0x80000000`）执行暖重启，保留 `TCSR_BOOT_MISC_DETECT` 中的 EDL 标志供 PBL / XBL 直接进入高通 9008 模式。
- 兼容性与退出说明：`ResetRuntimeDxe` 内部会尝试通过 `PmicPwrOnProtocol` 清零重启原因，受启动期 PMIC 写屏蔽补丁影响时仅输出告警日志，不影响进入 9008；进入 9008 模式本身不改写任何闪存分区，若误触发，长按电源按键 + 音量下按键约 10 至 15 秒即可硬复位退出。

## `misc`（`+0x1000` Vendor Bootloader 块）持久化与一次性标志

在 UFS `misc` 分区偏移 `0x1000`（LBA 1）存放独立配置块，与 `0x0000` 的 AOSP BCB 及 `0x8000` 的 Virtual A/B 区域完全隔离：

- 数据格式：带有 `'PABL'` 魔数与 CRC32 校验。
- 持久化默认启动目标：保存 `Toggle Primary Boot OS` 设置（可在 `UEFI ESP` 与 `Post-ABL Fastboot` 之间切换）。
- 一次性菜单停留标志：供 `Reboot to Post-ABL Fastboot` 与 `fastboot oem reboot-post-abl` 使用；进入 `LinuxLoader` 后立即消费并清零该一次性标记，平时保持只读不写。
- 启动行为：当默认启动目标设为 `UEFI ESP` 时，正常开机或执行 `fastboot reboot` 将直通 ESP；通过菜单 `Reboot to Post-ABL Fastboot`、`fastboot oem reboot-post-abl` 或开机按住 `Vol Down` 可停留在 Fastboot 菜单；选择菜单 `START` 或执行 `fastboot continue` 则直接继续引导当前默认启动目标。

## VerifiedBoot 状态、USB 描述符与联想 GSN / PSN

- VerifiedBoot 与 `devinfo` 只读回退：在 `LinuxLoaderLib.c` 与 `DeviceInfo.c` 中恢复对 `QCOM_VERIFIEDBOOT_PROTOCOL` 的 `VBIsDeviceSecure` 与 `VBRwDeviceState (READ_CONFIG)` 调用；当协议调用失败或 magic 校验不匹配时，只读回退解析 GPT `devinfo` 分区（初始化阶段严格只读，绝不触发 `WRITE_CONFIG`）。
- USB Gadget 描述符：`UsbDescriptors.c` 已切换至联想原厂 / 标准 Android Fastboot USB VID/PID `0x18D1:0xD00D`（厂商 / 产品 / 接口字符串为 `Google` / `Android` / `fastboot`），在 Windows 设备管理器中枚举为标准 `Android Bootloader Interface`。
- 联想 GSN 与 PSN 动态读取：`Board.h` / `Board.c`、`FastbootCmds.c` 与 `FastbootMenu.c` 支持从 GPT `oemowninfo` 分区动态读取联想 GSN（偏移 `+0x00`，32 字节）与 PSN（偏移 `+0x21`，32 字节），保留原始大写 GSN 作为 `serialno` 与 USB `iSerialNumber`，并额外暴露 `fastboot getvar gsn` / `psn` 及 Fastboot UI 的 `PSN -` 显示行（当 `oemowninfo` 不可用时自动回退至备用序列号逻辑）。

## A/B 槽位重试计数保护（`PartitionTableUpdate`）

原厂 `abl` 在每次正常引导自编译 `boot` 时都会扣减 LUN4 GPT 中的 `RetryCount`，若未及时标记成功，连续重启 7 次后将耗尽重试计数并触发切槽或退回官方 Fastboot。为此做了如下修复：

- 恢复 `PartitionTableUpdate.c` 中 `IsUpdatePartitionAttributes()` 的 GPT 属性写回开关，并修复循环内的 `MaxHandles` 重置问题。
- 在 `LinuxLoader` 启动时调用 `MarkCurrentSlotSuccessful()`，自动将当前活动槽位 `boot_a` / `boot_b` 的 LUN4 主/备 GPT 属性置为 `Successful=1`、`RetryCount=7`、`Unbootable=0`。
- 该操作保持幂等：当活动槽位属性已满足上述状态时，不产生额外的磁盘写入。
