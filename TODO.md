# TODO

当前版本已完成基础启动验证（DXE / BDS / `LinuxLoader` / Fastboot UI / 按键与 USB Gadget 均工作），但在产品化与原厂行为对齐方面仍有以下待办事项：

## 1. [x] 恢复 `VBIsDeviceSecure` 与 `VBRwDeviceState`（含只读 `devinfo` 分区回退）以修复安全启动与解锁状态读取
- **已解决**：已确认原厂由 `VerifiedBootDxe` 提供 `QCOM_VERIFIEDBOOT_PROTOCOL`（`VBIsDeviceSecure` + `VBRwDeviceState`），而非 `VBRWStateApp`；现已在 `LinuxLoaderLib.c` 与 `DeviceInfo.c` 中恢复对 `VBIsDeviceSecure` 和 `VBRwDeviceState (READ_CONFIG)` 的调用，并在 `VBRwDeviceState` 失败或 magic 校验不匹配时只读回退解析 GPT `devinfo` 分区（仅当两者均失败时使用只读内存默认值，初始化全程不触发 `WRITE_CONFIG`）。

## 2. [x] 修正 Fastboot USB VID/PID（已切换至原厂/标准 `0x18D1:0xD00D`）
- **已解决**：已核对联想 TB522FU 原厂 `abl_a.img` 的 `LinuxLoader` USB 描述符，确认原厂即使用标准 Android Fastboot ID（`0x18D1:0xD00D`、`Google` / `Android` / `fastboot`、接口类/子类/协议 `0xFF / 0x42 / 0x03`，且 `DeviceDescriptor`、`SSDeviceDescriptor`、`TotalConfigDescriptor`、`TotalSSConfigDescriptor` 与当前实现一致）。现已将 `src_overlay/Platforms/QcomModulePkg/Library/FastbootLib/UsbDescriptors.c` 中的 `FAST_BOOT_VENDOR` 与 `FAST_BOOT_IDPRODUCT` 更新为 `0x18D1` / `0xD00D`，Windows 设备管理器枚举为标准 **`Android Bootloader Interface`**，不再显示为 `Surface Duo Fastboot`（`0x045E:0x0C2F`）。

## 3. [x] 尊重联想 GSN / PSN 读取逻辑（`oemowninfo` 分区）
- **已解决**：逆向分析联想 TB522FU 原厂 `abl_a.img`（`uefi_read_oemowninfo`，`0x82688` / `0x70d8c` / `0x70dc4` / `0x1b26c`）证实，原厂直接从裸 GPT 分区 **`oemowninfo`** 读取 **GSN**（偏移 `+0x00`，32 字节）与 **PSN**（偏移 `+0x21`，32 字节），无需对 `persist` 分区做 ext4 解析或访问 RPMB。现已在 `Board.h` / `Board.c` 中实现 `BoardReadLenovoGsn` / `BoardReadLenovoPsn` 并在 `BoardSerialNum` 中优先返回保留原始大写的 GSN（仅在 `oemowninfo` 缺失或无效时回退至 UFS/eMMC CRC32），同时在 `FastbootCmds.c` 发布 `getvar gsn` / `psn`（及 `serialno`）、在 `FastbootMenu.c` 显示 `PSN - ` 与 `Serial Number - `，并由 `UsbDescriptors.c` 自动将大写 GSN 写入 USB `iSerialNumber`。

## 4. [x] 启动时自动标记当前槽位 `Successful=1` 并重置 `RetryCount=7`
- **已解决**：上游 `mu_aloha_platforms` 的 `PartitionTableUpdate.c` 将 `IsUpdatePartitionAttributes()` 注释屏蔽为恒返回 `FALSE`，且自编译 `LinuxLoader` 启动时未设置当前活动槽位的 `PART_ATT_SUCCESSFUL_VAL`，导致每次经过原厂 `abl` 正常启动自编译 `boot` 时，原厂 `abl` 都会扣减 LUN4 GPT 的 `RetryCount`，重启 7 次后触发 `HandleActiveSlotUnbootable` 切槽或退回官方 Fastboot。现已启用 `IsUpdatePartitionAttributes()`、修复 `UpdatePartitionAttributes()` 循环内 `MaxHandles` 重置，并在 `LinuxLoader` 启动时调用 `MarkCurrentSlotSuccessful()` 幂等地写回 LUN4 主/备 GPT（`Successful=1`、`RetryCount=7`、`Unbootable=0`）。
