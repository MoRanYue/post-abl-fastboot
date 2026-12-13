#!/system/bin/sh
MODDIR="${0%/*}"
LOG_FILE="/data/adb/pabl_ota/logs/service.log"

while [ "$(getprop sys.boot_completed)" != "1" ]; do
    sleep 1
done

mkdir -p /data/adb/pabl_ota/logs
{
    date
    "$MODDIR/bin/pabl_otad" status
} >"$LOG_FILE" 2>&1
