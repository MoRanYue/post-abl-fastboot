# Fastboot UI 渲染模拟器

Fastboot UI 渲染模拟器用于在宿主机（Windows / Linux / WSL2）上直接编译并运行仓库内实际的 Fastboot 菜单、多语言字库、厂商扩展信息行与底部串口日志窗绘制代码，按指定分辨率输出像素级一致的界面预览与交互体验。

## 设计原理

模拟器不单独重写前端绘制逻辑，而是通过位于 `tools/fastboot_ui_sim/shim/` 的轻量级 UEFI / Qcom 宿主机桩层，直接把以下真实固件源码编译为本地渲染工作进程 `pabl_ui_sim_worker`：

- `src_overlay/Platforms/QcomModulePkg/Library/BootLib/DrawUI.c`（缩放倍率计算、UTF-8 换行、RGB 渐变字色、24×24 中文字模渲染）
- `src_overlay/Platforms/QcomModulePkg/Library/BootLib/FastbootMenu.c`（主菜单、Reboot 子菜单、RPMB 动态子菜单、16 行设备信息与深夜提示）
- `src_overlay/Platforms/QcomModulePkg/Library/BootLib/UnlockMenu.c`（Bootloader 解锁/回锁、RPMB 清零防回滚与切换区域确认页）
- `src_overlay/Platforms/QcomModulePkg/Library/BootLib/MenuKeysDetection.c`（按键导航状态机、主启动目标与语言切换、`misc` 配置持久化）
- `src_overlay/Platforms/QcomModulePkg/Library/PablI18nLib/PablI18nLib.c`（中英双语字符串表与内置 24×24 汉字点阵）
- `src_overlay/Platforms/QcomModulePkg/Library/OemPlatformLib/OemPlatformLibLenovo.c`、`OemPlatformLibXiaomi.c`、`OemPlatformLibNull.c`（运行时按厂商配置分发）
- `src_overlay/Platforms/AndromedaPkg/Library/FrameBufferSerialPortLib/FrameBufferSerialPortLib.c`（底部 1/3 屏幕串口日志区、`font5x12` 点阵与青色分隔光标线）

ASCII 字体直接采用与 EDK2 `HiiDatabaseDxe` / `GraphicsConsoleDxe` 一致的 8×19 窄字模，按屏幕分辨率计算出的 `ScaleFactor` 整数倍放大；分辨率变更时会自动冷重启原生工作进程以保证帧缓冲尺寸与 `DrawUI.c` 静态分辨率缓存完全重新初始化。

## 环境要求

- Python 3.10+ 及 Pillow（`pip install pillow`）
- 宿主机 C 编译器：`gcc`（Windows 支持 MinGW64，例如 `D:\mingw64\bin\gcc.exe`）或 `clang`

## 启动方式

在仓库根目录执行：

```powershell
python tools/fastboot_ui_sim/sim_server.py
```

首次启动会自动检测并编译 `tools/fastboot_ui_sim/build/pabl_ui_sim_worker.exe`，随后在 `http://127.0.0.1:8765/` 启动本地 Web 界面并自动打开浏览器。

常用启动参数：

- `--device sm8750/lenovo-tb522`：指定初始或覆盖加载的设备档案（自动读取 `config/devices/<soc>/<device>.json`）
- `--scene fastboot|boot_executing|boot_update|boot_clean`：指定启动后渲染的场景（默认 `fastboot`）
- `--imagefv <path>`：手动指定 `imagefv*.img` 或 BMP/PNG 开机画面源文件
- `--config <path>`：指定本地配置 JSON 路径（交互模式默认自动读写 `tools/fastboot_ui_sim/sim_config.local.json`）
- `--no-config`：禁用本地配置的读取与自动保存
- `--width <px>` / `--height <px>`：覆盖模拟面板分辨率（影响 `DrawUI.c` 字体缩放与行列网格）
- `--export-width <px>` / `--export-height <px>`：覆盖导出 PNG 尺寸（`0` 表示保持面板原尺寸；仅指定一边时按原比例计算，缩小使用 `LANCZOS` 重采样，适合在原生分辨率渲染后导出紧凑文档配图）
- `--port 8765`：指定 HTTP 端口
- `--no-browser`：启动服务但不自动打开浏览器
- `--build-only`：仅编译原生 C 工作进程并退出
- `--rebuild`：强制重新编译原生 C 工作进程

## 开机画面与提示叠加模拟

浏览器顶部场景切换栏及无头模式均支持预览设备启动阶段的开机画面与提示叠加效果，背景图由 `tools/fastboot_ui_sim/imagefv_extract.py` 自动从固件 UEFI Firmware Volume（LZMA 压缩 FV）中提取并缓存至 `tools/fastboot_ui_sim/build/splash/`：

- 纯净开机 Logo（`boot_clean`）：在关联联想 `lenovo-tb522` 配置时自动检索工作区 `TB522_Readback_+2/**/imagefv_a.img` 并提取 `main_logo1.bmp`（3840x2560）；若切换为非联想机型且工作区无对应原厂 `imagefv`，默认回退为纯黑背景，亦可在面板中手动指定自定义 `imagefv` 或任意图片路径
- 执行提示（`boot_executing`）：先恢复开机 Logo 帧缓冲，再调用真实固件函数 `DisplayBootExecutingOverlay()` 在屏幕底部（Y = 76%）居中绘制中/英双语 PABL-FB 运行横幅，同时屏蔽底部串口日志输出以保持开机画面纯净
- 更新提示（`boot_update`）：根据模拟版本号、模拟新版本可用开关状态及语言设置，调用真实固件函数 `DisplayBootUpdateHintOverlay()` 绘制黄色 OTA 更新横幅；当未启用更新提示或模拟版本号未高于当前构建版本时与实际实机一致保持静默不显示

可独立运行 `imagefv_extract.py` 查看或导出任意 `imagefv` 中的图像资源：

```powershell
python tools/fastboot_ui_sim/imagefv_extract.py TB522_Readback_+2/GeekFlashTool_Readback_20261211211239100/imagefv_a.img --list
```

## 本地配置文件持久化

交互模式（未使用 `--no-config` 与 `--headless`）启动后，模拟器会自动读取 `tools/fastboot_ui_sim/sim_config.local.json` 中上一次保存的设备预设、分辨率、串口/区域开关、演示串号、预览场景与 `imagefv` 设置，并在右侧面板修改或菜单内按键切换语言/主系统/解锁状态后自动写回该文件（该文件已列入 `.gitignore`，不会污染 Git 状态）。如需恢复，可点击右侧面板顶部的重置按钮或启动时传入 `--no-config`。

## 交互与配置说明

键盘导航（焦点不在文本输入框或下拉框内时生效）：

- 方向上键（ArrowUp）：模拟音量加（`SCAN_UP`），向上切换菜单项
- 方向下键（ArrowDown）：模拟音量减（`SCAN_DOWN`），向下切换菜单项
- Enter 键：模拟电源键（`SCAN_SUSPEND`），选中当前菜单项（支持进入 Reboot / RPMB 子菜单、进入 Unlock/RPMB 二级确认页、切换中英文与默认启动系统等；重启或关机等终态动作会被安全拦截并记录到顶部事件栏与日志窗）

右侧配置面板支持实时调整：

- 设备预设、面板分辨率与导出尺寸：一键加载 `config/devices/sm8750/*.json` 中的分辨率与厂商能力开关，或手动输入面板宽×高（320..4096）并支持横竖屏对调。由于固件 `DrawUI.c` 最小字模为 1x（8×19 px），直接将面板设为 `720×480` 等低分辨率会导致行数不足（仅 25 行）且无法留出底部 1/3 日志区；界面会在面板行数 `< 30` 时显示提示并提供一键恢复设备原分辨率渲染、仅将导出 PNG 缩放为目标尺寸（如 `720×480`）的按钮，也可通过导出宽高输入框或快捷按钮（`原尺寸`、`720×480`、`960×640`、`50%`、`25%`）自由指定导出尺寸
- 厂商 OEM 能力开关：`oem_library`（`lenovo` / `xiaomi` / `null`）、`has_oemowninfo`、`has_rpmb_region`、`has_boardid_dxe`、`has_bl_unlock_sn` 等；切换至联想配置时会自动增加 `Build Display ID`、`PSerialno`、`RPMB/oemowninfo Region` 行并在 `RPMB Operations >` 子菜单中生成区域切换项
- 自定义演示串号与版本：可自由填写脱敏演示用的 `Banner Model`、`Product Name`、`Serialno / GSN`、`PSerialno`、`Build Display ID` 及模拟 OTA 更新提示
- 设备状态与日志窗：支持切换 `Secure Boot`、`Device Unlocked`、`Unlock Critical`、`FRP OEM Unlock`、`Current Slot`、`Primary Boot OS`、`UI Language`、`Trailing Boot` 状态、`Super Partition` 状态、电池电压告警、深夜提示时段以及底部 1/3 串口日志窗开关，并支持向日志窗注入测试日志与导出原分辨率无损 PNG 截图

菜单内通过方向键与 Enter 触发的状态变化（例如切换语言、切换默认启动系统、切换 FRP OEM 开关、确认解锁/回锁或切换 RPMB 区域）会反向同步回右侧面板。

## 无头渲染模式（CLI / 自动化截图）

不启动 Web 服务器，直接按指定配置与按键序列渲染并导出原分辨率 PNG（无头模式默认不修改本地持久化配置；如需加载可显式传入 `--config`）：

```powershell
python tools/fastboot_ui_sim/sim_server.py --headless --device sm8750/lenovo-tb522 --set ui_language=1 --keys DOWN,DOWN,ENTER --dump-png out_rpmb_zh.png
python tools/fastboot_ui_sim/sim_server.py --headless --device sm8750/lenovo-tb522 --export-width 720 --export-height 480 --dump-png out_doc_720x480.png
python tools/fastboot_ui_sim/sim_server.py --headless --device sm8750/lenovo-tb522 --scene boot_executing --set ui_language=1 --dump-png out_boot_exec_zh.png
python tools/fastboot_ui_sim/sim_server.py --headless --device sm8750/lenovo-tb522 --scene boot_update --set update_available=1 --set ui_language=1 --dump-png out_boot_upd_zh.png
```
