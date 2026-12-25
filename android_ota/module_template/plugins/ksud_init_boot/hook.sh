#!/system/bin/sh
# Built-in PABL-FB OTA Bridge plugin: ksud_init_boot
# Manages stock init_boot RO shadow export and fail-closed KernelSU OTA patching.

EVENT="${1:-${PABL_EVENT:-}}"
PABL_BIN="${PABL_BIN:-/dev/pabl_ota/pabld}"
DATA_DIR="${PABL_DATA_DIR:-/data/adb/pabl_ota}"
ACTIVE_SLOT="${PABL_ACTIVE_SLOT:-a}"
TARGET_SLOT="${PABL_TARGET_SLOT:-b}"
BYNAME_DIR="${PABL_BYNAME_DIR:-/dev/block/by-name}"
KSUD_RESTORE="${PABL_KSUD_RESTORE_INIT_BOOT:-1}"
KSUD_PATCH="${PABL_KSUD_PATCH_OTA:-1}"
KSUD_KMI_CFG="${PABL_KSUD_KMI:-auto}"

resolve_ksud() {
    if [ -n "${PABL_KSUD_BIN:-}" ] && [ -x "${PABL_KSUD_BIN}" ]; then
        printf '%s' "${PABL_KSUD_BIN}"
        return 0
    fi
    for _c in /data/adb/ksud /data/adb/ksu/bin/ksud; do
        if [ -x "$_c" ]; then
            printf '%s' "$_c"
            return 0
        fi
    done
    return 1
}

is_valid_kmi() {
    case "$1" in
        android*-*.*)
            return 0
            ;;
        *)
            return 1
            ;;
    esac
}

detect_kmi() {
    _ksud="$1"
    if [ -n "$KSUD_KMI_CFG" ] && [ "$KSUD_KMI_CFG" != "auto" ]; then
        if is_valid_kmi "$KSUD_KMI_CFG"; then
            printf '%s' "$KSUD_KMI_CFG"
            return 0
        fi
        return 1
    fi

    _rel="$(uname -r 2>/dev/null)"
    case "$_rel" in
        *.*-android*)
            _ver="${_rel%%-*}"
            _maj="${_ver%%.*}"
            _rest="${_ver#*.}"
            _min="${_rest%%.*}"
            _after="${_rel#*-android}"
            _gen="$(printf '%s' "$_after" | sed 's/^\([0-9][0-9]*\).*/\1/')"
            if [ -n "$_gen" ] && [ -n "$_maj" ] && [ -n "$_min" ]; then
                _cand="android${_gen}-${_maj}.${_min}"
                if is_valid_kmi "$_cand"; then
                    printf '%s' "$_cand"
                    return 0
                fi
            fi
            ;;
    esac

    if [ -n "$_ksud" ] && [ -x "$_ksud" ]; then
        _out="$("$_ksud" boot-info current-kmi 2>/dev/null | head -n 1 | tr -d '\r\n ')"
        if is_valid_kmi "$_out"; then
            printf '%s' "$_out"
            return 0
        fi
    fi
    return 1
}

case "$EVENT" in
    shadow_prepare)
        STOCK_IB="${DATA_DIR}/stock/slot_${ACTIVE_SLOT}/init_boot.img"
        if [ ! -r "$STOCK_IB" ] && [ "$KSUD_RESTORE" = "1" ]; then
            "$PABL_BIN" heartbeat "exporting stock init_boot_${ACTIVE_SLOT} via ksud"
            if ! "$PABL_BIN" restore-init-boot --no-reload >/dev/null 2>&1; then
                "$PABL_BIN" plugin-meta --key stock_present --val "0"
                "$PABL_BIN" report --level info --code IB_RESTORE_SKIPPED "auto-export stock init_boot_${ACTIVE_SLOT} skipped (no ksud backup)"
                exit 0
            fi
        fi

        if [ -r "$STOCK_IB" ]; then
            "$PABL_BIN" shadow-add --part init_boot --file "$STOCK_IB"
            "$PABL_BIN" plugin-meta --key stock_present --val "1"
            "$PABL_BIN" report --level info --code IB_SHADOW_READY "registered RO shadow for init_boot_${ACTIVE_SLOT}"
        else
            "$PABL_BIN" plugin-meta --key stock_present --val "0"
        fi
        exit 0
        ;;

    ota_pre_migrate)
        if [ "$KSUD_PATCH" != "1" ]; then
            "$PABL_BIN" report --level info --code KSUD_DISABLED "ksud_patch_ota=0, skipping preflight"
            exit 0
        fi
        KSUD="$(resolve_ksud)"
        if [ -z "$KSUD" ]; then
            "$PABL_BIN" report --level error --action abort --code KSUD_MISSING "ksud binary not found (/data/adb/ksud or /data/adb/ksu/bin/ksud)"
            exit 1
        fi
        KMI="$(detect_kmi "$KSUD")"
        if [ -z "$KMI" ]; then
            "$PABL_BIN" report --level error --action abort --code KMI_DETECT_FAILED "cannot detect KMI for ksud boot-patch (set ksud_kmi in config.conf)"
            exit 1
        fi
        "$PABL_BIN" plugin-meta --key kmi --val "$KMI"
        "$PABL_BIN" report --level info --code KSUD_PREFLIGHT_OK "ksud ready ($KSUD, kmi=$KMI)"
        exit 0
        ;;

    ota_post_migrate)
        if [ "$KSUD_PATCH" != "1" ]; then
            "$PABL_BIN" report --level info --code KSUD_DISABLED "ksud_patch_ota=0, skipping patch"
            exit 0
        fi
        KSUD="$(resolve_ksud)"
        if [ -z "$KSUD" ]; then
            "$PABL_BIN" report --level error --action abort --code KSUD_MISSING "ksud binary not found (/data/adb/ksud or /data/adb/ksu/bin/ksud)"
            exit 1
        fi
        KMI="$(detect_kmi "$KSUD")"
        if [ -z "$KMI" ]; then
            "$PABL_BIN" report --level error --action abort --code KMI_DETECT_FAILED "cannot detect KMI for ksud boot-patch"
            exit 1
        fi

        TARGET_IB_BAK="${DATA_DIR}/stock/slot_${TARGET_SLOT}/init_boot.img"
        HAS_IB=0
        DEV_ARG=""
        if [ -n "${PABL_TEST_INIT_BOOT_DEV:-}" ] && [ -e "${PABL_TEST_INIT_BOOT_DEV}" ]; then
            HAS_IB=1
            DEV_ARG="${PABL_TEST_INIT_BOOT_DEV}"
        elif [ -e "${BYNAME_DIR}/init_boot_${TARGET_SLOT}" ] || [ -e "/dev/block/by-name/init_boot_${TARGET_SLOT}" ]; then
            HAS_IB=1
        fi

        if [ "$HAS_IB" = "1" ]; then
            "$PABL_BIN" heartbeat "archiving stock init_boot_${TARGET_SLOT}"
            if [ -n "$DEV_ARG" ]; then
                "$PABL_BIN" block-backup --part init_boot --slot target --dev "$DEV_ARG" --out "$TARGET_IB_BAK"
            else
                "$PABL_BIN" block-backup --part init_boot --slot target --out "$TARGET_IB_BAK"
            fi
            if [ $? -ne 0 ]; then
                "$PABL_BIN" report --level error --action abort --code IB_BACKUP_FAILED "failed to archive stock init_boot_${TARGET_SLOT}"
                exit 1
            fi
        fi

        TMP_DIR="${DATA_DIR}/work/ksud_tmp"
        LOG_FILE="${DATA_DIR}/logs/ksud_patch.log"
        mkdir -p "$TMP_DIR" "${DATA_DIR}/logs"
        rm -rf "${TMP_DIR:?}"/*

        "$PABL_BIN" heartbeat "running ksud boot-patch --ota --kmi $KMI --flash"
        (
            cd "$TMP_DIR" || exit 125
            if [ "$HAS_IB" = "1" ]; then
                if [ -n "$DEV_ARG" ]; then
                    "$PABL_BIN" block-exec-rw --part init_boot --slot target --dev "$DEV_ARG" -- \
                        "$KSUD" boot-patch --ota --kmi "$KMI" --flash
                else
                    "$PABL_BIN" block-exec-rw --part init_boot --slot target -- \
                        "$KSUD" boot-patch --ota --kmi "$KMI" --flash
                fi
            else
                "$KSUD" boot-patch --ota --kmi "$KMI" --flash
            fi
        ) >"$LOG_FILE" 2>&1
        PATCH_RC=$?
        rm -rf "${TMP_DIR:?}"/*

        LAST_LINE="$(awk 'NF { line=$0 } END { print line }' "$LOG_FILE" 2>/dev/null | tr -d '\r')"
        if [ "$PATCH_RC" -ne 0 ]; then
            "$PABL_BIN" report --level error --action abort --code KSUD_PATCH_FAILED \
                "ksud boot-patch --ota --kmi $KMI --flash failed (rc=$PATCH_RC): ${LAST_LINE:-see logs/ksud_patch.log}"
            exit 1
        fi

        "$PABL_BIN" plugin-meta --key kmi --val "$KMI"
        "$PABL_BIN" plugin-meta --key last_patched_slot --val "_${TARGET_SLOT}"
        "$PABL_BIN" report --level info --code KSUD_PATCH_OK \
            "ksud boot-patch succeeded for slot _${TARGET_SLOT} (kmi=$KMI)"
        exit 0
        ;;

    *)
        exit 0
        ;;
esac
