#!/system/bin/sh
# Example PABL-FB OTA Bridge plugin: dtbo_battery_unlock
#
# Demonstrates two OTA compatibility strategies for a dynamically patched `dtbo`:
#   MODE=shadow (default, recommended):
#     - Registers stock dtbo_<active> as a read-only shadow inside update_engine's
#       private namespace without touching the physical active partition.
#     - On ota_post_migrate (before setActiveBootSlot), backs up the newly flashed
#       stock dtbo_<target>, invokes a custom patcher (patch_dtbo.sh / patch_dtbo)
#       to remove battery capacity limits, and writes + verifies dtbo_<target>.
#   MODE=physical_restore:
#     - On ota_pre_start (before update_engine reads source partitions), temporarily
#       restores stock dtbo_<active> onto the physical active partition.
#     - On ota_post_migrate, archives stock dtbo_<target> and writes patched dtbo_<target>.
#     - On ota_migrate_failed / ota_reset, automatically restores patched dtbo_<active>.

EVENT="${1:-${PABL_EVENT:-}}"
PABL_BIN="${PABL_BIN:-/dev/pabl_ota/pabld}"
PLUGIN_DIR="${PABL_PLUGIN_DIR:-$(dirname "$0")}"
PDATA="${PABL_PLUGIN_DATA_DIR:-/data/adb/pabl_ota/plugin_data/dtbo_battery_unlock}"
ACTIVE_SLOT="${PABL_ACTIVE_SLOT:-a}"
TARGET_SLOT="${PABL_TARGET_SLOT:-b}"

# Optional plugin-specific settings file under plugin_data:
#   DTBO_MODE=shadow | physical_restore
#   PATCH_CMD=/path/to/patcher   (signature: <patcher> <in_stock_dtbo> <out_patched_dtbo>)
#   DEGRADE_ON_NODE_MISSING=1|0
#   NOTIFY_ON_EVENT=1|0
DTBO_MODE="shadow"
PATCH_CMD="${PLUGIN_DIR}/patch_dtbo"
DEGRADE_ON_NODE_MISSING="0"
NOTIFY_ON_EVENT="1"
if [ -r "${PDATA}/settings.conf" ]; then
    # shellcheck disable=SC1091
    . "${PDATA}/settings.conf"
fi
if [ -z "${PATCH_CMD}" ]; then
    PATCH_CMD="${PLUGIN_DIR}/patch_dtbo"
fi

send_notice() {
    if [ "${NOTIFY_ON_EVENT}" = "1" ]; then
        "$PABL_BIN" notify --title "DTBO Battery Unlock" --tag "pabl_plugin_dtbo_battery_unlock" "$1" >/dev/null 2>&1 || true
    fi
}

STOCK_ACTIVE="${PDATA}/stock_dtbo_${ACTIVE_SLOT}.img"
STOCK_TARGET="${PDATA}/stock_dtbo_${TARGET_SLOT}.img"
PATCHED_ACTIVE="${PDATA}/patched_dtbo_${ACTIVE_SLOT}.img"
PATCHED_TARGET="${PDATA}/patched_dtbo_${TARGET_SLOT}.img"
PHYSICAL_RESTORED_FLAG="${PDATA}/.active_restored_to_stock"

dev_arg_for() {
    if [ "$1" = "active" ] && [ -n "${PABL_TEST_DTBO_ACTIVE_DEV:-}" ]; then
        printf '%s' "${PABL_TEST_DTBO_ACTIVE_DEV}"
    elif [ "$1" = "target" ] && [ -n "${PABL_TEST_DTBO_TARGET_DEV:-}" ]; then
        printf '%s' "${PABL_TEST_DTBO_TARGET_DEV}"
    fi
}

run_block_backup() {
    _slot="$1"
    _out="$2"
    _dev="$(dev_arg_for "$_slot")"
    if [ -n "$_dev" ]; then
        "$PABL_BIN" block-backup --part dtbo --slot "$_slot" --dev "$_dev" --out "$_out"
    else
        "$PABL_BIN" block-backup --part dtbo --slot "$_slot" --out "$_out"
    fi
}

run_block_write() {
    _slot="$1"
    _in="$2"
    _extra="$3"
    _dev="$(dev_arg_for "$_slot")"
    if [ -n "$_dev" ]; then
        # shellcheck disable=SC2086
        "$PABL_BIN" block-write --part dtbo --slot "$_slot" --dev "$_dev" --in "$_in" $_extra
    else
        # shellcheck disable=SC2086
        "$PABL_BIN" block-write --part dtbo --slot "$_slot" --in "$_in" $_extra
    fi
}

case "$EVENT" in
    shadow_prepare)
        if [ "$DTBO_MODE" = "shadow" ] && [ -r "$STOCK_ACTIVE" ]; then
            "$PABL_BIN" shadow-add --part dtbo --file "$STOCK_ACTIVE"
            "$PABL_BIN" plugin-meta --key mode --val "shadow"
            "$PABL_BIN" plugin-meta --key stock_active --val "present"
            "$PABL_BIN" report --level info --code DTBO_SHADOW_READY "registered RO shadow for dtbo_${ACTIVE_SLOT}"
        else
            "$PABL_BIN" plugin-meta --key mode --val "$DTBO_MODE"
            "$PABL_BIN" plugin-meta --key stock_active --val "$([ -r "$STOCK_ACTIVE" ] && echo present || echo missing)"
        fi
        exit 0
        ;;

    ota_pre_start)
        if [ "$DTBO_MODE" != "physical_restore" ]; then
            exit 0
        fi
        if [ ! -r "$STOCK_ACTIVE" ]; then
            "$PABL_BIN" report --level error --action abort --code DTBO_STOCK_MISSING \
                "missing stock backup ${STOCK_ACTIVE} before OTA start"
            exit 1
        fi
        "$PABL_BIN" heartbeat "backing up live patched dtbo_${ACTIVE_SLOT}"
        if ! run_block_backup active "$PATCHED_ACTIVE"; then
            "$PABL_BIN" report --level error --action abort --code DTBO_LIVE_BACKUP_FAILED \
                "failed to back up active dtbo_${ACTIVE_SLOT}"
            exit 1
        fi
        "$PABL_BIN" heartbeat "restoring stock dtbo_${ACTIVE_SLOT} for OTA diff"
        if ! run_block_write active "$STOCK_ACTIVE" "--allow-active-slot"; then
            "$PABL_BIN" report --level error --action abort --code DTBO_RESTORE_FAILED \
                "failed to restore stock dtbo_${ACTIVE_SLOT}"
            exit 1
        fi
        : > "$PHYSICAL_RESTORED_FLAG"
        "$PABL_BIN" report --level info --code DTBO_PRE_OTA_RESTORED \
            "restored stock dtbo_${ACTIVE_SLOT} before OTA"
        exit 0
        ;;

    ota_post_migrate)
        "$PABL_BIN" heartbeat "archiving new stock dtbo_${TARGET_SLOT}"
        if ! run_block_backup target "$STOCK_TARGET"; then
            "$PABL_BIN" report --level error --action abort --code DTBO_TARGET_BACKUP_FAILED \
                "failed to archive stock dtbo_${TARGET_SLOT}"
            exit 1
        fi

        if [ ! -x "$PATCH_CMD" ]; then
            if [ "$DEGRADE_ON_NODE_MISSING" = "1" ]; then
                "$PABL_BIN" report --level warn --action continue --code DTBO_PATCHER_MISSING \
                    "patcher ${PATCH_CMD} missing; keeping stock dtbo_${TARGET_SLOT}"
                exit 0
            fi
            "$PABL_BIN" report --level error --action abort --code DTBO_PATCHER_MISSING \
                "dtbo patcher not executable: ${PATCH_CMD}"
            exit 1
        fi

        "$PABL_BIN" heartbeat "patching dtbo_${TARGET_SLOT} to unlock battery capacity"
        rm -f "$PATCHED_TARGET"
        "$PATCH_CMD" "$STOCK_TARGET" "$PATCHED_TARGET"
        PRC=$?
        if [ "$PRC" -eq 42 ] && [ "$DEGRADE_ON_NODE_MISSING" = "1" ]; then
            # Convention: exit code 42 means target DTB node not found and target partition untouched
            "$PABL_BIN" report --level warn --action continue --code DTBO_NODE_NOT_FOUND \
                "battery node not found in new dtbo_${TARGET_SLOT}; keeping stock dtbo"
            send_notice "New dtbo_${TARGET_SLOT} skipped (node missing); kept stock dtbo."
            exit 0
        fi
        if [ "$PRC" -ne 0 ] || [ ! -s "$PATCHED_TARGET" ]; then
            "$PABL_BIN" report --level error --action abort --code DTBO_PATCH_FAILED \
                "dtbo dynamic patcher failed (rc=$PRC)"
            send_notice "OTA blocked: dtbo_${TARGET_SLOT} patcher failed (rc=$PRC)."
            exit 1
        fi

        "$PABL_BIN" heartbeat "flashing and verifying patched dtbo_${TARGET_SLOT}"
        if ! run_block_write target "$PATCHED_TARGET" ""; then
            "$PABL_BIN" report --level error --action abort --code DTBO_FLASH_FAILED \
                "failed to flash/verify patched dtbo_${TARGET_SLOT}"
            send_notice "OTA blocked: failed to flash patched dtbo_${TARGET_SLOT}."
            exit 1
        fi

        rm -f "$PHYSICAL_RESTORED_FLAG"
        "$PABL_BIN" plugin-meta --key last_patched_slot --val "_${TARGET_SLOT}"
        "$PABL_BIN" report --level info --code DTBO_PATCH_OK \
            "archived stock dtbo_${TARGET_SLOT} and flashed battery-unlocked dtbo"
        send_notice "Archived stock dtbo_${TARGET_SLOT} and flashed battery-unlocked dtbo."
        exit 0
        ;;

    ota_migrate_failed|ota_reset)
        if [ -f "$PHYSICAL_RESTORED_FLAG" ] && [ -r "$PATCHED_ACTIVE" ]; then
            "$PABL_BIN" heartbeat "rolling back active dtbo_${ACTIVE_SLOT} to patched image"
            if run_block_write active "$PATCHED_ACTIVE" "--allow-active-slot"; then
                rm -f "$PHYSICAL_RESTORED_FLAG"
                "$PABL_BIN" report --level info --code DTBO_ROLLBACK_OK \
                    "restored patched dtbo_${ACTIVE_SLOT} after ${EVENT}"
                send_notice "Rolled back dtbo_${ACTIVE_SLOT} to patched image after ${EVENT}."
            else
                "$PABL_BIN" report --level error --action continue --code DTBO_ROLLBACK_FAILED \
                    "failed to restore patched dtbo_${ACTIVE_SLOT} after ${EVENT}"
            fi
        fi
        exit 0
        ;;

    *)
        exit 0
        ;;
esac
