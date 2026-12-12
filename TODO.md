# TODO

当前版本已完成基础启动验证（DXE / BDS / `LinuxLoader` / Fastboot UI / 按键与 USB Gadget 均工作），但在产品化与原厂行为对齐方面仍有以下待办事项：

## 1. [x] 恢复 `VBIsDeviceSecure` 与 `VBRwDeviceState`（含只读 `devinfo` 分区回退）以修复安全启动与解锁状态读取
- **已解决**：已确认原厂由 `VerifiedBootDxe` 提供 `QCOM_VERIFIEDBOOT_PROTOCOL`（`VBIsDeviceSecure` + `VBRwDeviceState`），而非 `VBRWStateApp`；现已在 `LinuxLoaderLib.c` 与 `DeviceInfo.c` 中恢复对 `VBIsDeviceSecure` 和 `VBRwDeviceState (READ_CONFIG)` 的调用，并在 `VBRwDeviceState` 失败或 magic 校验不匹配时只读回退解析 GPT `devinfo` 分区（仅当两者均失败时使用只读内存默认值，初始化全程不触发 `WRITE_CONFIG`）。

## 2. 修正 Fastboot USB VID/PID（当前沿用 Surface Duo ID）
- **现状问题**：目前 `src_overlay/Platforms/QcomModulePkg/Library/FastbootLib/UsbDescriptors.c` 中的 Fastboot Gadget 描述符沿用了 Project Mu / Surface Duo 的 USB ID：
  - `FAST_BOOT_VENDOR = 0x045E`
  - `FAST_BOOT_IDPRODUCT = 0x0C2F`
  这会导致 Windows 自动将其识别为 **通用串行总线设备 (`USBDevice`) -> `Surface Duo Fastboot`**，而不会出现常见的 **`Android Bootloader Interface`** 设备项，容易引起用户误解（以为未进入 Fastboot 或驱动异常）。
- **后续方向**：将 Fastboot USB VID/PID 调整为标准 Android/Google Fastboot ID（如 `0x18D1:0xD00D`）或联想 TB522FU 原厂 Fastboot VID/PID，并核对 MSOS / WinUSB 接口描述，确保在主机端正确显示并兼容常用刷机工具。

## 3. 尊重联想 GSN / PSN 读取逻辑（`persist` 分区与 RPMB）
- **现状问题**：当前 Fastboot 序列号与设备信息读取走的是高通通用 SoC / 默认回退逻辑，未遵循联想平板的设备标识读取规范。
- **后续方向**：在 `VBRWStateApp` 状态与协议就位的前提下，实现联想原厂从 **`persist` 分区 / RPMB** 读取 **GSN** 与 **PSN** 的逻辑，并正确透传到 Fastboot 界面、`fastboot getvar` 变量以及 USB `iSerialNumber` 描述符中。
