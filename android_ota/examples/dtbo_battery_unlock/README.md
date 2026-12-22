# `dtbo_battery_unlock` 参考插件模板

本目录展示如何基于 `pabld` 事件总线与控制通道编写下游分区动态修补插件，以“OTA 前兼容原厂 `dtbo` 校验 → OTA 结束后备份新版原厂 `dtbo` 并动态写入解除电池锁容版 `dtbo`”为例。

## 部署方式

推荐通过 PABL-FB OTA Bridge 的 WebUI 直接一键安装 ZIP 压缩包：

1. 将本目录（包含标志文件 `pabl-fb-ota-plugin.prop`、`plugin.conf`、`hook.sh`、`customize.sh`、`settings.schema.json`、`web/index.html` 以及你自己的 `patch_dtbo`）打包为 `.zip`（支持扁平根目录或单层 `dtbo_battery_unlock/` 目录包裹）；
2. 打开 KernelSU 管理器中的 PABL-FB OTA Bridge WebUI -> 插件与事件钩子 -> 选择 `.zip` 压缩包 -> 点击「安装插件压缩包」；
3. 安装器将自动校验 `pabl-fb-ota-plugin.prop`、安全解压至 `/data/adb/pabl_ota/plugins/dtbo_battery_unlock/`、为脚本与 ELF 二进制自动设置 `0755`、非交互执行 `customize.sh` 并热重载守护进程（禁止在 `customize.sh` 中编写音量键选择或 stdin 交互，所有选项应放到 `settings.schema.json` 或 `web/index.html`）。

也可通过命令行直接安装或手动复制：

```sh
/data/adb/modules/pabl_ota_bridge/bin/pabld plugins install /sdcard/Download/dtbo_battery_unlock.zip
```

并放入你自己的 `patch_dtbo` 可执行脚本或 AArch64 二进制，约定接口为：

```text
patch_dtbo <input_stock_dtbo_path> <output_patched_dtbo_path>
```

- 退出码 `0`：修补成功，输出文件已就绪。
- 退出码 `42`（可选约定）：未找到目标电池容量节点且未改动目标分区；若在 `settings.conf` 中设置 `DEGRADE_ON_NODE_MISSING=1` 且 `plugin.conf` 允许 `allow_degrade=1`，将向 `pabld` 上报 `WARN` 并保留原厂 `dtbo` 放行 OTA。
- 其他非 `0` 退出码：按 `failure_policy=fail_closed` 阻断切槽并在 `module.prop` / WebUI 展示错误详情。

## 两种运行模式

在 `/data/adb/pabl_ota/plugin_data/dtbo_battery_unlock/settings.conf` 中可切换模式：

1. `DTBO_MODE=shadow`（默认，推荐）
   - 将当前系统版本的原厂 `dtbo` 放入 `/data/adb/pabl_ota/plugin_data/dtbo_battery_unlock/stock_dtbo_<active>.img`。
   - `pabld` 启动或 `reload` 时，插件在 `shadow_prepare` 事件通过 `pabld shadow-add --part dtbo --file ...` 注册只读影子，OTA 全程不触碰物理活动槽 `dtbo`。
   - OTA 切槽前（`ota_post_migrate`）自动归档新版原厂 `dtbo_<target>`，调用 `patch_dtbo` 生成新版解除锁容镜像并通过 `pabld block-write` 回读校验刷入。
2. `DTBO_MODE=physical_restore`
   - OTA 开始前（`ota_pre_start`，拦截 `setSlotAsUnbootable`）自动备份当前修改版并把原厂 `dtbo` 写回物理 `dtbo_<active>`；
   - OTA 切槽前（`ota_post_migrate`）备份新版原厂 `dtbo_<target>` 并刷入新版修改镜像；
   - 若 OTA 失败或取消（`ota_migrate_failed` / `ota_reset`），自动将原修改版刷回 `dtbo_<active>`。

## 本地脱机调试与 WebUI 配置

本模板同时包含两套可选前端配置入口，安装插件后在 PABL-FB OTA Bridge 的 WebUI 中点击插件卡片上的「配置」按钮即可使用：

- `settings.schema.json`：声明式配置表单，由主 WebUI 自动渲染（支持下拉、开关与本机文件浏览器），保存到 `/data/adb/pabl_ota/plugin_data/dtbo_battery_unlock/settings.conf`。
- `web/index.html`：自包含自定义配置页，通过主 WebUI 沙箱 `<iframe srcdoc>` 与 `window.PablPluginBridge` 桥接加载，可读写插件配置、调用文件浏览器、触发单步事件以及测试 `shell` 通知。

无需执行完整 OTA，可直接触发单个事件验证插件逻辑：

```sh
/data/adb/modules/pabl_ota_bridge/bin/pabld plugins list
/data/adb/modules/pabl_ota_bridge/bin/pabld plugins config-get dtbo_battery_unlock --json
/data/adb/modules/pabl_ota_bridge/bin/pabld plugins trigger shadow_prepare --plugin dtbo_battery_unlock
```
