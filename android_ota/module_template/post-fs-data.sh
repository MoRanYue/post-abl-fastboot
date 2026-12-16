#!/system/bin/sh
MODDIR="${0%/*}"
RUN_DIR="/dev/pabl_ota"
LIB64_LAYER="$RUN_DIR/lib64_layer"
LOG_DIR="/data/adb/pabl_ota/logs"

mkdir -p "$RUN_DIR" "$LIB64_LAYER" "$LOG_DIR"
chown 0:0 "$RUN_DIR" "$LIB64_LAYER"
chmod 0700 "$RUN_DIR"
chmod 0755 "$LIB64_LAYER"
chcon u:object_r:system_lib_file:s0 "$LIB64_LAYER" 2>/dev/null || true

if [ -x "$MODDIR/bin/pabl_ue_shim" ]; then
    cp -f "$MODDIR/bin/pabl_ue_shim" "$RUN_DIR/pabl_ue_shim"
    chown 0:2000 "$RUN_DIR/pabl_ue_shim"
    chmod 0755 "$RUN_DIR/pabl_ue_shim"
    chcon u:object_r:update_engine_exec:s0 "$RUN_DIR/pabl_ue_shim" 2>/dev/null || true
fi

if [ -f "$MODDIR/lib64/libpabl_ue_hook.so" ]; then
    cp -f "$MODDIR/lib64/libpabl_ue_hook.so" "$LIB64_LAYER/libpabl_ue_hook.so"
    chown 0:0 "$LIB64_LAYER/libpabl_ue_hook.so"
    chmod 0644 "$LIB64_LAYER/libpabl_ue_hook.so"
    chcon u:object_r:system_lib_file:s0 "$LIB64_LAYER/libpabl_ue_hook.so" 2>/dev/null || true
fi

if [ -x "$MODDIR/bin/pabl_otad" ]; then
    cp -f "$MODDIR/bin/pabl_otad" "$RUN_DIR/pabl_otad"
    chown 0:0 "$RUN_DIR/pabl_otad"
    chmod 0755 "$RUN_DIR/pabl_otad"
    "$RUN_DIR/pabl_otad" daemon >/dev/null 2>&1 &
fi
