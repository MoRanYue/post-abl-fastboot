#!/system/bin/sh
# Non-interactive installation bootstrap script for dtbo_battery_unlock.
# IMPORTANT: Interactive prompts (e.g. reading volume keys or stdin) are strictly forbidden.
# All runtime choices must be exposed via settings.schema.json / web/index.html.

PDATA="${PABL_PLUGIN_DATA_DIR:-/data/adb/pabl_ota/plugin_data/dtbo_battery_unlock}"
SETTINGS="${PDATA}/settings.conf"

mkdir -p "$PDATA"

if [ ! -f "$SETTINGS" ]; then
    cat <<'EOF' > "$SETTINGS"
DTBO_MODE=shadow
PATCH_CMD=''
DEGRADE_ON_NODE_MISSING=0
NOTIFY_ON_EVENT=1
EOF
    echo "- Initialized default settings at $SETTINGS (DTBO_MODE=shadow)"
else
    echo "- Preserved existing settings at $SETTINGS"
fi

echo "- dtbo_battery_unlock bootstrap complete (configure via WebUI -> Plugins -> Configure)"
exit 0
