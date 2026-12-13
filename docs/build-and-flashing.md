# 构建、校验、目录结构与刷入指南

[返回 README](../README.md)

本文档提供仓库目录说明、WSL2 Ubuntu 22.04 编译与自动化校验步骤，以及将构建产物刷入设备的具体方式。

## 1. 目录结构

```text
.
├── docs/                 # 分类技术文档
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
│   ├── build_pakala.sh           # 一键同步 src_overlay、编译预初始化程序、BootShim 与 V4 镜像
│   ├── no_avb_preinit.c          # 独立 AArch64 预初始化助手（用于 NO_AVB 场景二阶段 fstab 绑定）
│   ├── verify_rebuilt_images.py  # 自动化校验 BootShim、MemoryMap、BDS、全部 DXE 二进制补丁
│   ├── extract_logfs.py          # 从导出的 logfs 镜像提取启动与内核崩溃日志
│   ├── unpack_and_extract.py     # 参考/固件解包与 DXE 提取工具
│   └── sahara_900e_dump.py       # 900E Sahara 内存转储脚本
└── README.md
```

## 2. 构建与校验（WSL2 Ubuntu 22.04）

完整 EDK2 源码树与编译中间产物保留在 WSL2 ext4 工作区，构建脚本会自动同步 `src_overlay/` 并将最终产物回写至 `output/`（包含 `output/uefi_tb522_nosb_v4.img` 与 `output/SM8750_EFI_TB522_NOSB.fd`）：

```bash
# 1. 首次初始化 WSL2 构建环境（克隆 mu_aloha_platforms、安装 Python 3.11 依赖与 nuget）
bash scripts/setup_wsl_env.sh

# 2. 全量干净构建 BootShim 与 V4 引导镜像（输出到 output/uefi_tb522_nosb_v4.img）
bash scripts/build_pakala.sh

# 日常增量开发编译可使用：
CLEAN_BUILD=0 bash scripts/build_pakala.sh

# 3. 校验生成的 V4 镜像与全部补丁（需确认输出 ALL VERIFICATION CHECKS PASSED.）
python3 scripts/verify_rebuilt_images.py
```

在 Windows 侧亦可直接调用 WSL2 触发构建与校验：

```powershell
wsl -d Ubuntu-22.04 -e env CLEAN_BUILD=1 bash /mnt/f/AgentTempWorkzone/self_compiled_edkii_bootloader/scripts/build_pakala.sh
python scripts/verify_rebuilt_images.py
```

## 3. 刷入与测试

> [!IMPORTANT]
> 操作前必须先备份原厂 `boot` 分区。如有可能，进行全分区备份。
>
> 本设备原厂 Bootloader 不支持 `fastboot boot` 临时引导命令，且在常规 Fastboot 模式下屏蔽了 `fastboot flash` 写入。因此必须通过 `fastbootd` 或 EDL 刷入 `output/uefi_tb522_nosb_v4.img`。
>
> 若已启用尾随内核共存布局并希望在不覆盖内核的情况下更新 Post-ABL Fastboot，请使用 `fastboot flash pabl_fb`；仅当需要整分区覆盖或恢复原厂镜像时才使用 `fastboot flash boot`。

> [!CAUTION]
> **在 EDL（9008）模式下操作时，务必确认只写入当前活动槽位的 `boot_a` 或 `boot_b` 分区；误刷或误擦除 XBL、ABL、GPT 等关键引导分区，或在未备份的情况下破坏设备唯一出厂分区，可能导致设备永久变砖或不可逆损坏。**

### 方式一：通过 fastbootd 刷入

```powershell
adb reboot fastboot
fastboot flash boot output/uefi_tb522_nosb_v4.img
```

### 方式二：通过 EDL（9008）刷入

进入高通 9008 下载模式后，使用联想官方支持的 EDL 刷机工具将 `output/uefi_tb522_nosb_v4.img` 写入当前活动槽位的 `boot_a` 或 `boot_b` 分区即可。

### 方式三：在本 Fastboot 内直接更新

若设备当前已经运行本项目的 Post-ABL Fastboot 界面，且槽位尾随区已刷入 Android/Linux 内核（`kernel_boot`），请使用 `pabl_fb` 仅就地更新前段固件并保留尾随内核：

```powershell
fastboot flash pabl_fb output/uefi_tb522_nosb_v4.img
```

如需覆盖整个 `boot` 分区（例如彻底还原原厂完整 `boot.img`）：

```powershell
fastboot flash boot <stock_boot.img>
```
