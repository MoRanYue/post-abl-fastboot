#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
NDK_BIN="/home/user/ndk/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin"
CC="${NDK_BIN}/aarch64-linux-android35-clang"
CXX="${NDK_BIN}/aarch64-linux-android35-clang++"

if [[ ! -x "$CC" || ! -x "$CXX" ]]; then
    echo "ERROR: Android NDK r29 compiler not found at $NDK_BIN" >&2
    exit 1
fi

BUILD_DIR="$SCRIPT_DIR/build"
STAGE_DIR="$BUILD_DIR/module_stage"
OUT_DIR="$SCRIPT_DIR/output"

rm -rf "$BUILD_DIR"
mkdir -p "$BUILD_DIR" "$OUT_DIR"
cp -a "$SCRIPT_DIR/module_template" "$STAGE_DIR"
mkdir -p "$STAGE_DIR/bin" "$STAGE_DIR/system/bin" "$STAGE_DIR/system/lib64"

COMMON_CFLAGS=(-O2 -Wall -Wextra -Werror -fPIE -mbranch-protection=standard -I"$SCRIPT_DIR/src")
COMMON_LDFLAGS=(-pie)

echo "[1/5] Building pabl_ue_shim (AArch64)..."
"$CC" "${COMMON_CFLAGS[@]}" "${COMMON_LDFLAGS[@]}" \
    "$SCRIPT_DIR/src/pabl_ue_shim.c" \
    -o "$STAGE_DIR/system/bin/update_engine"

echo "[2/5] Building libpabl_ue_hook.so (AArch64)..."
"$CXX" -O2 -Wall -Wextra -Werror -std=c++20 -fPIC -shared -mbranch-protection=standard \
    "$SCRIPT_DIR/src/pabl_ue_hook.cpp" \
    -lbinder_ndk -ldl -llog \
    -o "$STAGE_DIR/system/lib64/libpabl_ue_hook.so"

echo "[3/5] Building pabl_otad (AArch64)..."
"$CC" "${COMMON_CFLAGS[@]}" "${COMMON_LDFLAGS[@]}" -pthread \
    "$SCRIPT_DIR/src/pabl_otad.c" \
    "$SCRIPT_DIR/src/trailing_boot_host.c" \
    "$SCRIPT_DIR/src/crypto_util.c" \
    -o "$STAGE_DIR/bin/pabl_otad"

echo "[4/5] Building host lossless round-trip test binary..."
clang -O2 -Wall -Wextra -Werror -I"$SCRIPT_DIR/src" \
    "$SCRIPT_DIR/src/test_lossless_roundtrip.c" \
    "$SCRIPT_DIR/src/trailing_boot_host.c" \
    "$SCRIPT_DIR/src/crypto_util.c" \
    -o "$BUILD_DIR/test_lossless_roundtrip"

echo "[5/5] Verifying ELF symbols & BTI and packaging ZIP..."
llvm-readelf -n "$STAGE_DIR/system/bin/update_engine" "$STAGE_DIR/system/lib64/libpabl_ue_hook.so" "$STAGE_DIR/bin/pabl_otad" | grep -E "File:|BTI|PAC" || true
llvm-readelf -Ws "$STAGE_DIR/system/lib64/libpabl_ue_hook.so" | grep "_ZN4aidl7android8hardware4boot13BpBootControl17setActiveBootSlotEi"

chmod 0755 "$STAGE_DIR/bin/pabl_otad" "$STAGE_DIR/system/bin/update_engine" \
    "$STAGE_DIR/post-fs-data.sh" "$STAGE_DIR/service.sh" "$STAGE_DIR/customize.sh" "$STAGE_DIR/uninstall.sh"
chmod 0644 "$STAGE_DIR/system/lib64/libpabl_ue_hook.so" "$STAGE_DIR/module.prop" "$STAGE_DIR/sepolicy.rule"

ZIP_PATH="$OUT_DIR/pabl_ota_bridge.zip"
rm -f "$ZIP_PATH"
(cd "$STAGE_DIR" && python3 -c "
import os, zipfile
out = '$ZIP_PATH'
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as zf:
    for root, dirs, files in os.walk('.'):
        dirs.sort()
        for f in sorted(files):
            p = os.path.join(root, f)
            arc = os.path.relpath(p, '.')
            zf.write(p, arc)
print('Created', out, os.path.getsize(out), 'bytes')
")
