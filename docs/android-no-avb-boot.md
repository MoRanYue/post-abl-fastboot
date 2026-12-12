# NO_AVB 场景下的 Android 引导实现与限制

[返回 README](../README.md)

本文档说明当当前活动槽位缺失 `vbmeta` 分区时，如何通过 Post-ABL Fastboot APP（`fastboot boot`）完整引导原厂 Android 15（ZUXOS），以及当前采用 `orange` / `unlocked` bootconfig 绕过方案的实现细节与已知限制。

## 背景与阻塞链路

在目标槽位刻意移除 `vbmeta_a` / `pvmfw_a` 的分区布局下，原厂 ABL 与自编译 Post-ABL Fastboot 在启动 Linux 时均会判定 `GetAVBVersion() == NO_AVB`，进而走 `LoadImageNoAuthWrapper()` 无校验分支。此前在该模式下直接通过 `fastboot boot` 拉起原厂 `boot_a.img`，会依次触发四层阻塞：

1. 原厂 ABL 交接与 UEFI 退出异常：若沿用 EDK2 默认空设备树或退出 UEFI 时触发 AArch64 全缓存维护断言，会导致黑屏或死锁；若在 `ExitBootServices` 后误触栈内存，会在开启内核前崩溃。
2. 一阶段 `first_stage_ramdisk` 等待 `vbmeta` 超时：`vendor_boot` 内置的 `first_stage_ramdisk/fstab.qcom` 带有 `avb=vbmeta` 与 `avb=vbmeta_system` 标志，一阶段 `init` 轮询 10 秒找不到 `vbmeta_a` 后直接触发内核崩溃或重启进入 900E。
3. TEE KeyMint 与 StrongBox SPU 未初始化：`NO_AVB` 路径原本不会调用 `KeyMasterSetRotAndBootState()` 与 `SetVerifiedBootHash()`（及联动 `ShareKeyMintInfoWithSPU()`），同时也不向 `bootconfig` 写入 VerifiedBoot 参数，导致 `vold` 尝试初始化或解密 `/data` 时从 Keystore2 / KeyMint 收到 `-30`（`VERIFICATION_FAILED`）与 `-45`（`SECURE_HW_ACCESS_DENIED`），并伴随 `spss_utils` 30 秒事件等待超时，最终自动重启进入 recovery。
4. 二阶段 `mount_all --early` 在 `/dataext` 处中止：一阶段挂载 `/vendor` 之后，二阶段 `init` 会执行 `mount_all /vendor/etc/fstab.qcom --early` 挂载只读镜像 `/vendor/etc/fstab.qcom`。该文件第 75 行的 `/dataext` 带有 `avb=vbmeta`；若 `bootconfig` 传递的是锁定状态（`verifiedbootstate=green`、`vbmeta.device_state=locked`），`libfs_avb` 会因找不到 `vbmeta_a` 而拒绝挂载并中断后续条目，致使 `persist`、`/vendor/firmware_mnt`、`/vendor/dsp`、`/vendor/bt_firmware`、`qmcs` 与 `spunvm` 全部未挂载，进而导致 ADSP/CDSP/WLAN 固件加载失败、多个 vendor HAL 反复崩溃并卡死在开机动画。

## 实现机制

### 原厂 ABL 交接透传与安全退出 UEFI

- 设备树与配置透传：`PrePi.c` 捕获原厂 ABL 传入的 FDT 物理地址，由 `BootLinux.c`（`CaptureStockAblHandoff` / `ApplyStockAblFdt`）快照原厂 FDT、kernel cmdline 与 `bootconfig`，并维护 `pakala_ramoops@f3000000` 保留内存区域以保留内核崩溃现场。
- 缓存与寄存器跳转：`ShutdownServices.c` 移除在 AArch64 下会触发 `ASSERT(FALSE)` 的全缓存维护接口，改为针对栈区执行范围清刷与指令缓存无效化；`BootLinux.c` 将 `BS_BL_END` 时间戳记录移至 `ShutdownUefiBootServices()` 之前，并以纯寄存器传递参数执行 `JumpToKernel64`，避免关闭数据缓存后访问已分配栈内存。

### 一阶段 `fstab` 内存 CPIO 覆写

在 `BootLinux.c` 中通过 `ShouldStripFirstStageAvb()` 检测当前槽位是否缺少 `vbmeta`（如 `GetAVBVersion() == NO_AVB`）。命中时，`LoadAddrAndDTUpdate()` 在内存中解压 `vendor_boot` ramdisk 的 LZ4 legacy 块，解析 `newc` CPIO 提取 `first_stage_ramdisk/fstab.qcom`，执行以下纯内存替换后追加一个高优先级 `newc` CPIO 覆盖归档至合成 ramdisk 末尾：

- 剔除各逻辑分区与系统分区的 `avb=...` 及 `avb_keys=...` 挂载参数。
- 注释带有 `avb` 的裸 `emmc` 占位分区条目（`boot`、`init_boot`、`vendor_boot`、`dtbo`、`recovery`）。
- 全程只修改内存镜像，不改动磁盘上的 `vendor_boot_a` 或任何只读分区。

### `NO_AVB` 路径下的 KeyMint 与 SPU 注入

在 `VerifiedBoot.c` 的 `LoadImageNoAuthWrapper()` 中：

- 在调用 `LoadImageNoAuth()` 覆写 `Info->Images[0].ImageSize` 为纯内核大小之前，先保存原始启动镜像缓冲区指针与完整大小 `OrigBootBuf` / `OrigBootSize`。
- 在加载完成启动镜像后调用 `ProvisionKeyMintForNoAvb()`，从原始镜像末尾读取 64 字节 `AVBf` footer 及指向的 `AVB0` 元数据块，提取 OEM 公钥、`com.android.build.boot.os_version`、`com.android.build.boot.security_patch` 与 VBMeta SHA-256 摘要；若镜像未附带 `AVBf` footer，则依次回退至 `boot_img_hdr_v3.os_version`、预设版本号与镜像头部摘要。
- 固定以 `Data.Color = GREEN` 与 `Data.IsUnlocked = FALSE` 调用 `KeyMasterSetRotAndBootState()` 与 `SetVerifiedBootHash()`，向 TEE Keymaster TA 注入 Root of Trust、BootState 与 VerifiedBootHash，并由 `KeymasterClient.c` 自动通过 `ShareKeyMintInfoWithSPU()`（`SPSSDxe_ShareKeyMintInfo()`）同步共享给 SPU 驱动。实机日志确认上述两次调用均返回 `Success`，使 `vold` 能够正常完成 `/data` 的 `encryptFstab` 建密钥与挂卷流程。

> [!CAUTION]
> **在 `ProvisionKeyMintForNoAvb()` 中绝不可将 `Data.Color` 设为非 `GREEN` 值调用 `KeyMasterSetRotAndBootState()`；在 `efuse=1` 的安全设备上，`KeymasterClient.c` 在 `BootState->Color != GREEN` 分支会调用 `SetFuse(TZ_HLOS_IMG_TAMPER_FUSE)` 与 `SetFuse(TZ_HLOS_TAMPER_NOTIFY_FUSE)`，可能触发不可逆的硬件/安全状态篡改熔丝。**

### 二阶段 `mount_all` 绕过与 `bootconfig` 注入

当 `ShouldStripFirstStageAvb()` 成立时，`BootLinux.c` 在构建合并后的 `bootconfig` 时额外写入：

- `androidboot.verifiedbootstate=orange`
- `androidboot.keymaster=1`
- `androidboot.vbmeta.device_state=unlocked`

二阶段 `init` 执行 `/vendor/etc/init/hw/init.target.rc` 中的 `mount_all /vendor/etc/fstab.qcom --early` 时，`libfs_avb` 依据解锁态进入跳过路径（`unlock state, skip /dataext verify`），仅跳过带 `avb=vbmeta` 且无法找到 `vbmeta_a` 的 `/dataext`，而不会中断 `mount_all` 流程，从而正常挂载 `/mnt/vendor/persist`、`/vendor/firmware_mnt`、`/vendor/dsp`、`/vendor/bt_firmware`、`/mnt/vendor/qmcs` 与 `/mnt/vendor/spunvm`，随后由 `--late` 完成 `/data` FBE 加密挂载并拉起完整桌面系统。

### `metadata` / `userdata` 清零注意事项

`LinuxLoaderLib.c` 中的 `ErasePartition()` 调用块擦除协议（`EraseBlocks()`）时会返回 `EFI_SUCCESS`，但在当前 UFS 固件/驱动组合下不会真正清零 `metadata` 顶部的 F2FS 超级块。若设备此前在完整 AVB 环境下建立过 `/data` FBE 密钥，切换至 `NO_AVB` 后 `vold` 仍可能以旧密钥验证失败（`-30`）而退回 recovery；此时需通过 `fastboot flash` 向 `metadata` 与 `userdata` 写入头部全零镜像（例如 4 MiB 全零文件）以清除 F2FS 超级块，令系统按 `formattable` 规则重新格式化并初始化新的 FBE 密钥。

## `ORANGE` / `unlocked` 方案的限制与权衡（Drawbacks）

1. 系统属性呈现橙色解锁态：`androidboot.verifiedbootstate=orange` 与 `androidboot.vbmeta.device_state=unlocked` 会直接映射为只读属性 `ro.boot.verifiedbootstate=orange` 与 `ro.boot.vbmeta.device_state=unlocked`，向用户空间暴露未锁定状态，可能影响 Play Integrity / SafetyNet、银行或政企应用风控以及依赖设备锁态的高级别 DRM 能力。
2. KeyMint 底层状态与 `ro.boot.*` 属性存在差异：为了避免触发篡改熔丝并维持 KeyMint 建密钥可用，TEE KeyMint / SPU 接收的是 `Color=GREEN` 与 `IsUnlocked=FALSE`，而内核/Android `bootconfig` 呈现为 `orange` / `unlocked`。同时比对 Key Attestation 硬件证明与系统启动属性的一致性检测工具将能察觉这一不匹配。
3. `/dataext` 分区默认未挂载：只读 `/vendor` 内的 `/vendor/etc/fstab.qcom` 对 `/dataext` 声明了 `avb=vbmeta`；在当前依赖 `unlocked` 绕过的模式下，`libfs_avb` 会跳过 `/dataext` 的哈希树构建与挂载，该分区内容不会出现在 `/dataext`（若业务确实需要挂载 `/dataext`，后续需结合 `overlayfs` 在内存中另行覆写 `/vendor/etc/fstab.qcom`）。
4. 失去只读系统分区的 dm-verity 完整性保护：一阶段内存 CPIO 移除了 `system`、`system_ext`、`product`、`vendor`、`vendor_dlkm`、`system_dlkm`、`odm` 的 `avb` 参数，二阶段跳过 `/dataext` 校验，因此系统启动期间不再验证这些分区的块级完整性。
5. Debug Ramdisk 属性触发门控放宽：在 `ro.boot.verifiedbootstate=orange` 条件下，AOSP 一阶段 `init` 允许 ramdisk 中的 `/force_debuggable` 与 `/adb_debug.prop` 生效。正式发布的 Bootloader 构建不会注入上述调试文件，但若通过未签名镜像将调试文件注入 ramdisk，即可降低调试权限门槛。
6. 跨 AVB 状态切换需重建用户数据加密：由于 `NO_AVB` 路径注入给 KeyMint 的 BootState / VBH 摘要与原厂完整 `vbmeta` 链存在差异，两套状态之间的 `/data` FBE 密钥通常不互通，首次从原厂环境切入或回退时需重新清空并初始化 `metadata` 与 `userdata`。
