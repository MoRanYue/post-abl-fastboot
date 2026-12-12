# AGENTS.md

本文件面向在本仓库协作开发的 AI 代理，约定 Windows 仓库与 WSL2 编译工作区的边界及交付流程。

## 1. 双端工作区结构

- **Windows 端（Git 主仓库 / 真值来源）**：`f:\AgentTempWorkzone\self_compiled_edkii_bootloader`
  - 对应 WSL2 挂载路径：`/mnt/f/AgentTempWorkzone/self_compiled_edkii_bootloader`
  - 所有源码覆盖层修改、脚本维护、文档记录与 Git 提交均在此目录完成。
- **WSL2 端（本地 ext4 编译工作区）**：`Ubuntu-22.04` 中的 `/home/user/edkii_tb522_work`（`$WORK_DIR`）
  - 包含上游仓库 `mu_aloha_platforms/`、Python 3.11 虚拟环境 `venv/`、`.nuget/packages/` 与 `bin/nuget`。
  - **禁止直接将完整 EDK2 源码树放在 `/mnt/f` 下编译**；所有 Clang/Stuart 编译与 `Build/PakalaPkg/` 中间产物必须保留在 WSL2 ext4 中，仅通过构建脚本同步 `src_overlay/`（约 10 MB）与回写 `output/` 成品。

## 2. 标准修改与交付规范

1. **修改代码与约束**
   - 源码与平台配置改动集中在 `src_overlay/`（[scripts/build_pakala.sh](scripts/build_pakala.sh) 会在构建时将其覆盖到 WSL2 `mu_aloha_platforms/` 并自动导出 `src_overlay/patches/qcom_fastboot_esp_menu.patch`）。
   - 所有文本文件（`.c`、`.h`、`.inf`、`.inc`、`.dsc`、`.fdf`、`.py`、`.sh`、`.md` 等）**必须保持纯 LF（`\n`）换行**；在 Windows 侧编辑后需在 WSL2 中执行 `sed -i 's/\r$//'` 去回车。
   - **禁止修改本地只读原厂备份/转储目录**（`extracted_tb522/`、`TB522_Readback_+2/`、`ramdump_900e/`、`unpacked_uefi_app/`、`uefi_app.img` 等，已在 `.gitignore` 中排除）。
   - 禁止在代码或校验脚本中硬编码个人设备的真实 GSN / PSN 序列号，所有设备标识必须在运行时从分区动态读取。
   - 严禁把 `DeviceInfoInit` 的初始化回退写成 `WRITE_CONFIG`（初始化流程必须保持只读）。

2. **WSL2 编译构建**
   - 日常开发修改可启用增量编译以缩短耗时（保留 WSL2 ext4 中的 `Build/PakalaPkg` 与 `BootShim.bin`）：

     ```bash
     wsl -d Ubuntu-22.04 -e env CLEAN_BUILD=0 bash /mnt/f/AgentTempWorkzone/self_compiled_edkii_bootloader/scripts/build_pakala.sh
     ```

   - 阶段性完整交付或修改核心头文件 / `.dsc` / `.fdf` 后，建议执行全量干净编译：

     ```bash
     wsl -d Ubuntu-22.04 -e env CLEAN_BUILD=1 bash /mnt/f/AgentTempWorkzone/self_compiled_edkii_bootloader/scripts/build_pakala.sh
     ```

   - 仅交付 BootImg **v4** 格式镜像：`output/uefi_tb522_nosb_v4.img`（及伴随产物 `output/SM8750_EFI_TB522_NOSB.fd`）。

3. **自动化校验（必做）**
   - 每次构建完成后，必须运行校验脚本并确认输出 `ALL VERIFICATION CHECKS PASSED.`：

     ```powershell
     python f:\AgentTempWorkzone\self_compiled_edkii_bootloader\scripts\verify_rebuilt_images.py
     ```

   - 若新增/调整关键驱动补丁或行为，需同步补充 `scripts/verify_rebuilt_images.py` 的断言。

4. **Windows Git 本地提交规范（默认不要推送）**
   - 统一在 Windows 仓库根目录 `f:\AgentTempWorkzone\self_compiled_edkii_bootloader` 使用 Windows `git` 执行状态检查与提交，不要在 WSL2 中单独初始化或篡改 `.git` 状态：

     ```powershell
     git status --short
     git add -A
     git commit -m "<type>(<scope>): <summary>"
     ```

   - 提交前务必确认 `git status --short` 中**不包含** `TB522_Readback_+2/`、`ramdump_900e/`、`extracted_*`、`unpacked_*`、`output/` 或 `uefi_app.img`。
   - **不要推送（`git push`）或发布 Release**，除非用户明确指令要求推送（仓库为私有状态且未明确授权前仅保留本地提交）。
