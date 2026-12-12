# TODO

当前版本已完成基础启动验证（DXE / BDS / `LinuxLoader` / Fastboot UI / 按键与 USB Gadget 均工作），但在产品化与原厂行为对齐方面仍有以下待办事项：

## 1. [x] 恢复 `VBIsDeviceSecure` 与 `VBRwDeviceState`（含只读 `devinfo` 分区回退）以修复安全启动与解锁状态读取
- **已解决**：已确认原厂由 `VerifiedBootDxe` 提供 `QCOM_VERIFIEDBOOT_PROTOCOL`（`VBIsDeviceSecure` + `VBRwDeviceState`），而非 `VBRWStateApp`；现已在 `LinuxLoaderLib.c` 与 `DeviceInfo.c` 中恢复对 `VBIsDeviceSecure` 和 `VBRwDeviceState (READ_CONFIG)` 的调用，并在 `VBRwDeviceState` 失败或 magic 校验不匹配时只读回退解析 GPT `devinfo` 分区（仅当两者均失败时使用只读内存默认值，初始化全程不触发 `WRITE_CONFIG`）。

## 2. [x] 修正 Fastboot USB VID/PID（已切换至原厂/标准 `0x18D1:0xD00D`）
- **已解决**：已核对联想 TB522FU 原厂 `abl_a.img` 的 `LinuxLoader` USB 描述符，确认原厂即使用标准 Android Fastboot ID（`0x18D1:0xD00D`、`Google` / `Android` / `fastboot`、接口类/子类/协议 `0xFF / 0x42 / 0x03`，且 `DeviceDescriptor`、`SSDeviceDescriptor`、`TotalConfigDescriptor`、`TotalSSConfigDescriptor` 与当前实现一致）。现已将 `src_overlay/Platforms/QcomModulePkg/Library/FastbootLib/UsbDescriptors.c` 中的 `FAST_BOOT_VENDOR` 与 `FAST_BOOT_IDPRODUCT` 更新为 `0x18D1` / `0xD00D`，Windows 设备管理器枚举为标准 **`Android Bootloader Interface`**，不再显示为 `Surface Duo Fastboot`（`0x045E:0x0C2F`）。

## 3. 尊重联想 GSN / PSN 读取逻辑（`persist` 分区与 RPMB）
- **现状问题**：当前 Fastboot 序列号与设备信息读取走的是高通通用 SoC / 默认回退逻辑，未遵循联想平板的设备标识读取规范。
- **后续方向**：在 `VBRWStateApp` 状态与协议就位的前提下，实现联想原厂从 **`persist` 分区 / RPMB** 读取 **GSN** 与 **PSN** 的逻辑，并正确透传到 Fastboot 界面、`fastboot getvar` 变量以及 USB `iSerialNumber` 描述符中。
