# 日志持久化与排障

[返回 README](../README.md)

本文档说明自编译 UEFI、`fastboot boot` 与内核早期 `ramoops` 日志在保留内存和 `logfs` FAT12 分区中的持久化布局、刷盘流程及导出方式。

## 1. 热重启保留内存窗口（`Kernel Log`: `0xF3000000..0xF3200000`, 2 MiB）

该窗口定义于 `PlatformMemoryMapLib.c`，避开原厂 FDT `/reserved-memory`、DXE Heap 与显示保留区。`BootLinux.c` 会在内核 DTB `/reserved-memory/pakala_ramoops@f3000000` 注入 2 MiB `no-map` 节点保护整段内存，并自动注入对应的 `ramoops` 内核命令行参数：

| 物理地址区间 | 大小 | 用途 |
| --- | --- | --- |
| `0xF3000000 .. 0xF30BFFFF` | `6 × 128 KiB` | Linux `ramoops` dmesg / Oops / Panic 记录槽位 |
| `0xF30C0000 .. 0xF30FFFFF` | `256 KiB` | Linux `ramoops` 控制台环形日志区 |
| `0xF3100000 .. 0xF310FFFF` | `64 KiB` | UEFI `MU_RING_LOG` 实时镜像（`LIVE_RING`, `'MULG'`） |
| `0xF3110000 .. 0xF311FFFF` | `64 KiB` | 上一轮 UEFI 崩溃/未落盘日志冻结区（`PREV_RING`, `'PLOG'`） |

## 2. `logfs` FAT12 分区目录布局

`LinuxLoaderLib.c` 通过 `gEfiLogFSPartitionGuid` 与 GPT 标签 `logfs` 严格定位 LUN4 上的目标分区，不重格式化、不修改根目录原厂文件，并在 `WriteTruncatedLogFsFile` 中先截断旧文件再写入、强制保留至少 `1 MiB` 剩余空间：

| 路径 | 轮转策略 | 说明 |
| --- | --- | --- |
| `\UefiLog0..9.txt` | 原厂管理（只读不改） | 原厂 PBL / XBL / ABL 轮转日志 |
| `\FASTBOOT\FBLOG0..7.TXT` | 8 槽位轮转（索引 `\FASTBOOT\INDEX.TXT`） | 当次启动 `MU_RING_LOG`（SEC → DXE → BDS → `LinuxLoader` / `fastboot boot`） |
| `\FASTBOOT\PREVLOG.TXT` | 覆盖单文件 | 热重启后从 `PREV_RING` 抢救的上一轮 UEFI 日志与异常寄存器/栈回溯 |
| `\KERNEL\KLOG0..3.TXT` | 4 槽位轮转（索引 `\KERNEL\INDEX.TXT`） | 从 `ramoops` 控制台环形区归档的内核早期启动日志 |
| `\KERNEL\KPANIC.TXT` | 覆盖单文件 | 从 `ramoops` dmesg 槽位提取的最近一条内核 Oops / Panic 记录 |

## 3. 刷盘时机与接力落盘流程

- TPL 安全与去重：`FlushMuRingLogToLogFs` / `FlushPrevLogsToLogFs` 仅在 `CurrentTpl <= TPL_CALLBACK` 时执行（仅 `TPL_APPLICATION` 允许 `ConnectController`），并带有重入保护；同次启动内后续阶段仅在 `TotalWritten` 增长时覆盖同一 `FBLOGx.TXT` 槽位。
- 屏幕输出与落盘解耦：PrePi 与 DXE 启动阶段默认不绘制屏幕文本日志（粒度 2，用于保留原厂开机 Logo），进入 `LinuxLoader` 后按 `misc` 中 `oem toggle-log-display <0|1>` 的持久化状态决定是否开启屏显；即使处于静默或关闭状态，`MuRingLogWrite` 仍全程正常写入 `UEFI RESV`、`LIVE_RING` 并归档至 `logfs`，致命 CPU 异常仍通过 `SerialPortWriteCritical` 在屏幕输出。
- 接力落盘流程：
  1. `FrameBufferSerialPortLib.c` 每次 `MuRingLogWrite` 同步写入 `UEFI RESV` 与 `LIVE_RING` 并回写 D-Cache；新启动检测到 `UEFI RESV` 被 XBL 清零时，先将上一轮 `LIVE_RING` 冻结至 `PREV_RING`。
  2. `LinuxLoader.c` 在初始化完成后先调用 `FlushPrevLogsToLogFs()` 归档 `PREV_RING` 与内核 `ramoops`，再调用 `FlushMuRingLogToLogFs("fastboot-init")`。
  3. 后续关键路径按需追加刷盘：`cmd-boot-start` / `cmd-boot-auth` / `cmd-boot-fail`（`FastbootCmds.c`）、`boot-linux-addr` / `boot-linux-dt` / `boot-linux-pre-ebs` / `boot-linux-exit`（`BootLinux.c`）、`boot-esp`（`LinuxLoader.c`）、`exit-bs` / `reboot` / `shutdown`（`ShutdownServices.c`）。

## 4. 导出日志与 900E 内存转储

- 导出 `logfs` 日志：热重启回到本 Fastboot 后，执行 `fastboot fetch logfs logfs.img` 拉取完整分区镜像。如果当前设备被判定为锁定状态，可参考 [Fastboot 扩展命令与安全门控](fastboot-commands.md) 先执行 `fastboot oem allow-dangerous-commands 1` 再拉取。拉取完成后，可使用 [scripts/extract_logfs.py](../scripts/extract_logfs.py) 解析 FAT12 镜像并提取其中的 `\FASTBOOT\` 与 `\KERNEL\` 等日志目录（默认读取 `logfs.img` 并输出至 `logfs_out`，也可通过位置参数和 `-o` / `--output` 指定输入镜像与输出目录）：

  ```powershell
  python scripts/extract_logfs.py
  python scripts/extract_logfs.py path/to/logfs.img -o path/to/out_dir
  ```
- 900E 内存转储：若设备进入高通 900E Sahara 转储模式，可使用 `scripts/sahara_900e_dump.py` 配合排障收集内存转储。
