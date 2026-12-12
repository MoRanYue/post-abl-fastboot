# Lenovo TB522FU (Y900 13" / `mojito`) EDK2 / Project Mu Fastboot UEFI Overlay

面向 **联想 Legion Tab Y900 13 英寸 (`TB522FU` / `mojito`)** 的自编译 Project Mu / EDK2 Fastboot UEFI 引导镜像覆盖层与构建脚本（基于 `Project-Aloha/mu_aloha_platforms` 的 SM8750 `PakalaPkg`，BootImg **v4**）。

> [!WARNING]
> 实验性早期版本（Alpha）。已知局限与待修复项请见 [TODO.md](TODO.md)。

## 目标硬件规格
- **机型 / 代号**：Lenovo Legion Tab Y900 13" / `TB522FU` (`mojito`)
- **SoC / 平台**：Qualcomm SM8750 (`Pakala`)
- **内存 / 存储**：12 GB LPDDR5X + UFS
- **显示面板**：`3840x2560` BOE NT36536E Dual-DSI Video-Mode LCD（`Panel_mojito_boe_nt36536e_38_dvt2.xml` 等）
- **Boot 镜像格式**：Android Boot Image **v4**（携带 `BootShim` 与 LZMA 压缩的 `SM8750_EFI.fd`）

## 目录结构
```text
.
├── src_overlay/          # 覆盖至 mu_aloha_platforms 的平台配置、源码修改、补丁与 TB522 DXE
│   ├── Platforms/
│   │   ├── AndromedaPkg/ # FB 3x 字体、SimpleFbDxe D-Cache flush、BDS 直通 LinuxLoader
│   │   ├── PakalaPkg/    # lenovo-tb522 12GB 内存表、3840x2560 GOP、SecProtocolFinderLib 等
│   │   └── QcomModulePkg/# LinuxLoader / Fastboot UI / Boot to ESP / Toggle Primary Boot OS
│   ├── Silicon/QC/Sm8750/
│   ├── build_cfg/
│   └── patches/          # 自动导出的 QcomModulePkg git diff 补丁
├── scripts/
│   ├── setup_wsl_env.sh          # WSL2 Ubuntu 22.04 编译环境与 mu_aloha_platforms 初始化
│   ├── build_pakala.sh           # 一键同步 src_overlay、编译 BootShim 与 PakalaPkg V4 镜像
│   ├── verify_rebuilt_images.py  # 自动化校验 BootShim、MemoryMap、BDS、全部 DXE 二进制补丁
│   ├── unpack_and_extract.py     # 参考/固件解包与 DXE 提取工具
│   └── sahara_900e_dump.py       # 900E Sahara 内存转储脚本
├── TODO.md
└── README.md
```

## 关键适配与修复摘要
1. **12 GB 内存映射与 `SecProtocolFinderLib`**：对齐 TB522FU 原厂 UEFI 布局（`Global SYNC 0x82600000`、`FD Reserved I 0xA7000000`、`DBI Dump 0xB81C0000`、`DXE Heap 0xBD930000`、`Kernel Log 0xF3000000 (2 MiB)`、`Display Reserved 0xFC800000`、`UEFI FD 0xFF300000`），修复 40 字节 TE RVA 协议扫描。
2. **`3840x2560` 帧缓冲日志与显示输出**：`FrameBufferSerialPortLib` 自适应 3 倍字体缩放、按行滚动清除及 D-Cache 回写；通过共享 `FBCON_WINDOW` 在进入 Fastboot UI 后将日志输出限定在屏幕下 1/3 区域（避免遮挡 `Device Info`），退出 Fastboot 启动 ESP 时恢复全屏输出；`SimpleFbDxe` 移除启动清屏并加入 `WriteBackDataCacheRange()`。
3. **Post-ABL DXE 二进制兼容性补丁（共 6 个驱动）**：
   - `ClockDxe.efi`（`@0x427c -> 13000014`）：跳过 `Clock_DriverInit` 末尾的 SM8750 **CESTA**（`disp_cesta` `/soc/cesta@af27000`）重初始化循环，避免清除 ABL 留下的显示硬件投票导致灰屏。
   - `SPMIDxe` / `PmicDxe` / `QcomWDogDxe` / `UFSDxe` / `UsbConfigDxe`：跳过 post-ExitBootServices 二次 IOMMU/外设初始化并保留 USB/UFS 状态（排除 `GlinkDxe`）。
4. **BDS 与 Fastboot 菜单**：移除多余启动项，直接引导 `LinuxLoader.efi` 进入带 `Boot to ESP`（`\EFI\BOOT\BOOTAA64.EFI`）的 Fastboot UI：
   - **定向 `PM_PON_SOFT_SPARE`（`PMK8550 SDAM_2 0x7148`）写入**：保留 `SPMIDxe` / `PmicDxe` 启动期全部 PMIC 写屏蔽补丁不动，仅在 `ShutdownServices.c` 的 `RebootDevice()` 即将重启前通过未修改的 `gQcomSpmiProtocolGuid`（`ReadLong` / `WriteLong`）按需写入 `0x7148`（`bits[7:1]`，保留 `bit 0`），使 **`Reboot to ABL`** 与 **`fastboot reboot bootloader`** 能够真正冷重启进入原厂 ABL Fastboot；`NORMAL_MODE`（`Reboot to Post-ABL Fastboot` / `fastboot reboot`）在位域已清零时不产生额外 SPMI 写。
   - **`misc`（`+0x1000` Vendor Bootloader 块）持久化与一次性标志**：在 `misc` 偏移 `0x1000`（LBA 1，与 `0x0000` AOSP BCB 及 `0x8000` Virtual A/B 隔离）保存带 `'PABL'` 魔数与 CRC32 校验的配置，用于持久化 **`Toggle Primary Boot OS`**（`UEFI ESP` / `Post-ABL Fastboot`）以及一次性标记 **`Reboot to Post-ABL Fastboot`** / **`fastboot oem reboot-post-abl`**（进入 `LinuxLoader` 后立即消费并清零该一次性标记；平时只读不写）。当默认启动目标为 `UEFI ESP` 时，正常开机（或 `fastboot reboot`）直通 ESP，通过 `Reboot to Post-ABL Fastboot`、`fastboot oem reboot-post-abl` 或开机按住 `Vol Down` 可停留在菜单；菜单 **`START`** 与 **`fastboot continue`** 则直接继续引导默认启动目标。
5. **VerifiedBoot 状态、USB 描述符与联想 GSN/PSN**：
   - 在 `LinuxLoaderLib.c` 与 `DeviceInfo.c` 中恢复对 `QCOM_VERIFIEDBOOT_PROTOCOL` 的 `VBIsDeviceSecure` 与 `VBRwDeviceState (READ_CONFIG)` 调用，并在其失败或 magic 不匹配时只读回退解析 GPT `devinfo` 分区。
   - `UsbDescriptors.c` 已切换至联想原厂/标准 Fastboot USB VID/PID `0x18D1:0xD00D`（`Google` / `Android` / `fastboot`）。
   - `Board.h` / `Board.c`、`FastbootCmds.c` 与 `FastbootMenu.c` 支持从 GPT `oemowninfo` 分区动态读取联想 **GSN**（`+0x00`, 32B）与 **PSN**（`+0x21`, 32B），保留大写 GSN 作为 `serialno` 与 USB `iSerialNumber`，并额外暴露 `fastboot getvar gsn` / `psn` 及 Fastboot UI `PSN - ` 行（`oemowninfo` 不可用时自动回退）。
6. **A/B 槽位重试计数保护（`PartitionTableUpdate`）**：恢复 `IsUpdatePartitionAttributes()` 的 GPT 属性写回开关与循环内 `MaxHandles` 重置，并在 `LinuxLoader` 启动时调用 `MarkCurrentSlotSuccessful()` 自动将当前活动槽位 `boot_a`/`boot_b` 的 LUN4 GPT 属性置为 `Successful=1`、`RetryCount=7`、`Unbootable=0`（幂等操作，已置位时不产生额外磁盘写入），避免原厂 `abl` 在多次重启后耗尽重试计数退回官方 Fastboot 或切槽。
7. **`logfs` 日志持久化、崩溃镜像与内核 `ramoops` 归档**：复用 LUN4 `logfs` FAT12 分区安全保存自编译 UEFI / `fastboot boot` 启动日志、UEFI 异常寄存器转储与内核早期 `ramoops` 日志（保留 ≥ 1 MiB 空闲空间且不触碰根目录原厂 `UefiLog0..9.txt`），并向内核注入 `ramoops` 命令行参数与 DTB `no-map` 保留内存节点。
8. **Bootloader 级 `fastboot fetch` 与易失性危险命令门控**：在 `FastbootLib` 中实现标准 `fetch:` 协议命令（对外报告 `max-fetch-size: 0x30000000`，即 768 MiB，内部复用 16 MiB `gTxBuffer` 按 4 MiB 流式读盘发送）、长命令（256 字节）与长分区名 `partition-size:` 查询修复、USB 断连状态机复位，以及当次启动纯内存易失的 `oem allow-dangerous-commands <0|1>` 临时绕过开关。

## 日志持久化与排障（`logfs`）

### 1. 热重启保留内存窗口（`Kernel Log`: `0xF3000000..0xF3200000`, 2 MiB）
位于 `PlatformMemoryMapLib.c`，避开原厂 FDT `/reserved-memory`、DXE Heap 与显示保留区；`BootLinux.c` 会在内核 DTB `/reserved-memory/pakala_ramoops@f3000000` 注入 2 MiB `no-map` 节点保护整段内存：

| 物理地址区间 | 大小 | 用途 |
| --- | --- | --- |
| `0xF3000000 .. 0xF30BFFFF` | `6 × 128 KiB` | Linux `ramoops` dmesg / Oops / Panic 记录槽位 |
| `0xF30C0000 .. 0xF30FFFFF` | `256 KiB` | Linux `ramoops` 控制台环形日志区 |
| `0xF3100000 .. 0xF310FFFF` | `64 KiB` | UEFI `MU_RING_LOG` 实时镜像（`LIVE_RING`, `'MULG'`） |
| `0xF3110000 .. 0xF311FFFF` | `64 KiB` | 上一轮 UEFI 崩溃/未落盘日志冻结区（`PREV_RING`, `'PLOG'`） |

### 2. `logfs` FAT12 分区目录布局
`LinuxLoaderLib.c` 通过 `gEfiLogFSPartitionGuid` + GPT 标签 `logfs` 严格定位目标分区，不重格式化、不修改根目录原厂文件，并在 `WriteTruncatedLogFsFile` 中先截断旧文件再写入、强制保留至少 `1 MiB` 剩余空间：

| 路径 | 轮转策略 | 说明 |
| --- | --- | --- |
| `\UefiLog0..9.txt` | 原厂管理（只读不改） | 原厂 PBL/XBL/ABL 轮转日志 |
| `\FASTBOOT\FBLOG0..7.TXT` | 8 槽位轮转（索引 `\FASTBOOT\INDEX.TXT`） | 当次启动 `MU_RING_LOG`（SEC → DXE → BDS → `LinuxLoader` / `fastboot boot`） |
| `\FASTBOOT\PREVLOG.TXT` | 覆盖单文件 | 热重启后从 `PREV_RING` 抢救的上一轮 UEFI 日志与异常寄存器/栈回溯 |
| `\KERNEL\KLOG0..3.TXT` | 4 槽位轮转（索引 `\KERNEL\INDEX.TXT`） | 从 `ramoops` 控制台环形区归档的内核早期启动日志 |
| `\KERNEL\KPANIC.TXT` | 覆盖单文件 | 从 `ramoops` dmesg 槽位提取的最近一条内核 Oops / Panic 记录 |

### 3. 刷盘时机与导出方式
* **TPL 安全与去重**：`FlushMuRingLogToLogFs` / `FlushPrevLogsToLogFs` 仅在 `CurrentTpl <= TPL_CALLBACK` 时执行（仅 `TPL_APPLICATION` 允许 `ConnectController`），带重入保护；同次启动内后续阶段仅在 `TotalWritten` 增长时覆盖同一 `FBLOGx.TXT` 槽位。
* **接力落盘流程**：
  1. `FrameBufferSerialPortLib.c` 每次 `MuRingLogWrite` 同步写入 `UEFI RESV` 与 `LIVE_RING` 并回写 D-Cache；新启动检测到 `UEFI RESV` 被 XBL 清零时，先将上一轮 `LIVE_RING` 冻结至 `PREV_RING`。
  2. `LinuxLoader.c` 在初始化完成后先调用 `FlushPrevLogsToLogFs()` 归档 `PREV_RING` 与内核 `ramoops`，再调用 `FlushMuRingLogToLogFs("fastboot-init")`。
  3. 后续关键路径按需追加刷盘：`cmd-boot-start` / `cmd-boot-auth` / `cmd-boot-fail`（`FastbootCmds.c`）、`boot-linux-addr` / `boot-linux-dt` / `boot-linux-pre-ebs` / `boot-linux-exit`（`BootLinux.c`）、`boot-esp`（`LinuxLoader.c`）、`exit-bs` / `reboot` / `shutdown`（`ShutdownServices.c`）。
* **导出日志**：热重启回到本 Fastboot 后，直接执行 `fastboot fetch logfs logfs.img` 拉取完整分区镜像并从 FAT12 中提取 `\FASTBOOT\` 与 `\KERNEL\` 文件即可（若当前设备被判定为锁定态，可先执行 `fastboot oem allow-dangerous-commands 1` 再拉取）。

## Fastboot 扩展命令与安全门控

### 1. `fastboot fetch`（物理 GPT 分区导出）
* **协议与分块大小**：在 `FastbootCmds.c` / `FastbootCmds.h` 中注册 `fetch:` 命令并发布 `getvar:max-fetch-size`（`0x30000000`，即 **768 MiB** / 805,306,368 字节，与 TB522 的 `max-download-size` 对齐，显著减少大分区拉取时的主机端刷屏）。设备端无需整块分配内存，内部以 `FASTBOOT_FETCH_IO_CHUNK_SIZE`（4 MiB）对齐流式读盘并通过现有 16 MiB DMA-safe `gTxBuffer` 发送。
* **语法与特性**：支持标准 `fetch:<partition>[:<offset>[:<size>]]`：
  * `offset` 与 `size` 同时支持 `0x` 十六进制与十进制，并在发包前完成边界与溢出校验；支持非 `4 KiB` 对齐的任意偏移与切片长度。
  * 自动兼容 A/B 活动槽位回退（例如 `boot` 自动解析至当前活动槽位 `boot_a`/`boot_b`）。
  * 修复了长命令截断（`MAX_FASTBOOT_COMMAND_SIZE` 放宽至 256 字节）、USB 断连状态机卡死（`FastbootResetState` 与 `WaitForTxComplete`）以及长分区名 `partition-size:` 动态回退查询（`MAX_GET_VAR_KEY_SIZE` 扩至 64 字节并在 `CmdGetVar` 补充 `GetPartitionSizeViaName` 回退）。
* **适用范围边界**：运行在 UEFI Bootloader 模式（`is-userspace: no`），可导出 UFS 上的任意物理 GPT 分区（如 `boot_a`、`vendor_boot_a`、`logfs`、`super` 等）；不支持直接单独导出 `super` 内部的动态逻辑分区（`system_a` 等需在 `fastbootd` 下拉取，或整盘拉取 `super` 后解包）。
* **使用示例**：
  ```powershell
  fastboot getvar max-fetch-size
  fastboot fetch logfs logfs.img
  fastboot fetch boot_a boot_a.img
  ```

### 2. `fastboot oem allow-dangerous-commands <0|1>`（当次启动易失绕过开关）
* **定位与易失性**：在 `FastbootCmds.c` 中维护纯内存静态标志 `mAllowDangerousCommands`（在 `FastbootCmdsInit()` 中初始化为 `FALSE`），**不会写入 `devinfo`、UFS 或 NVRAM**，重启后自动失效，用于在解锁状态读取不稳定时临时允许单次会话执行受锁状态保护的命令。
* **用法与状态查询**：
  ```powershell
  fastboot oem allow-dangerous-commands 1   # 开启当次启动绕过（返回 allow-dangerous-commands: 1 (volatile)）
  fastboot oem allow-dangerous-commands 0   # 关闭绕过（返回 allow-dangerous-commands: 0）
  fastboot oem allow-dangerous-commands     # 查询当前状态
  fastboot getvar allow-dangerous-commands  # 返回 yes / no（亦会在 oem device-info 中附带显示）
  ```
* **门控范围与保留项**：
  * 开启后允许在锁定状态下临时执行：`fetch:`、`flash:`、`erase:`、`set_active`、`boot`、`snapshot-update cancel` 以及 Critical 分区写入/擦除检查（`IsUnlocked () || mAllowDangerousCommands` / `IsUnlockCritical () || mAllowDangerousCommands`）。
  * **刻意保持真实状态不变的项目**：`getvar:unlocked`、`oem device-info` 中的 `Device unlocked` / `Device critical unlocked` 行仍如实反映底层 `IsUnlocked()` / `IsUnlockCritical()` 读取结果；`flashing unlock` / `lock` / `unlock_critical` / `lock_critical` 仍校验真实状态，避免误触发状态修改或擦除操作。

## 构建与校验（WSL2 Ubuntu 22.04）
```bash
# 1. 首次初始化 WSL2 构建环境（克隆 mu_aloha_platforms、安装 Python 3.11 依赖与 nuget）
bash scripts/setup_wsl_env.sh

# 2. 构建 BootShim 与 V4 引导镜像（输出到 output/uefi_tb522_nosb_v4.img）
bash scripts/build_pakala.sh

# 3. 校验生成的 V4 镜像与全部补丁
python3 scripts/verify_rebuilt_images.py
```

## 刷入与测试
> [!IMPORTANT]
> 本设备原厂 Bootloader **不支持 `fastboot boot` 临时引导命令**，且在常规 Fastboot 模式下**屏蔽了 `fastboot flash` 写入**。因此必须通过 **`fastbootd`** 或 **EDL（9008）** 刷入 `output/uefi_tb522_nosb_v4.img`（联想官方支持 EDL 刷机；操作前建议先备份当前槽位原厂 `boot` 镜像）。

### 方式一：通过 `fastbootd` 刷入（需已解锁 Bootloader）
```powershell
adb reboot fastboot
fastboot flash boot output/uefi_tb522_nosb_v4.img
```

### 方式二：通过 EDL（9008）刷入
进入高通 9008 下载模式后，使用联想官方支持的 EDL 刷机工具将 `output/uefi_tb522_nosb_v4.img` 写入当前活动槽位的 `boot_a` 或 `boot_b` 分区即可。

> [!NOTE]
> 本镜像的 Fastboot USB Gadget 描述符已对齐联想原厂 `abl_a.img`（`VID_18D1&PID_D00D`，厂商/产品/接口字符串为 `Google` / `Android` / `fastboot`），在 Windows 设备管理器中会枚举为标准 **`Android Bootloader Interface`**，可正常响应 `fastboot devices` 与各类 `fastboot` 命令。更多待办与已知局限请见 [TODO.md](TODO.md)。
