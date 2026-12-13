#!/system/bin/sh
SKIPUNZIP=0

ui_print "- Installing PABL-FB OTA Bridge"

set_perm_recursive "$MODPATH" 0 0 0755 0644
set_perm "$MODPATH/bin/pabl_otad" 0 0 0755
set_perm "$MODPATH/system/bin/update_engine" 0 2000 0755 u:object_r:update_engine_exec:s0
set_perm "$MODPATH/system/lib64/libpabl_ue_hook.so" 0 0 0644 u:object_r:system_lib_file:s0

mkdir -p /data/adb/pabl_ota/pinned \
         /data/adb/pabl_ota/stock/slot_a \
         /data/adb/pabl_ota/stock/slot_b \
         /data/adb/pabl_ota/work \
         /data/adb/pabl_ota/logs

if [ ! -f /data/adb/pabl_ota/config.conf ]; then
    cat <<'EOF' > /data/adb/pabl_ota/config.conf
# Comma-separated partitions to shadow on active slot and backfill from pinned/ on target slot.
# Note: init_boot is intentionally managed by KernelSU Manager.
pinned_partitions=abl,xbl
# Require OEM AVB public key SHA-256 continuity on boot_<target> before migration (FBE safety).
check_oem_pubkey=1
# Set to 1 to install /data/adb/pabl_ota/pinned/pabl_fb.img instead of copying front PABL-FB from active slot.
use_pinned_pabl_fb=0
EOF
fi

ui_print "- Data directory ready: /data/adb/pabl_ota"
ui_print "- Remember to import stock & pinned abl/xbl baselines with pabl_otad init-baseline before OTA!"
