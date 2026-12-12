#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_WIN="$(cd "${SCRIPT_DIR}/.." && pwd)"
WORK_DIR="${WORK_DIR:-$HOME/edkii_tb522_work}"
MU_DIR="${WORK_DIR}/mu_aloha_platforms"
OUT_DIR="${REPO_WIN}/output"
LOG_DIR="${REPO_WIN}/scripts"
CLEAN_BUILD="${CLEAN_BUILD:-1}"

mkdir -p "${WORK_DIR}/.nuget/packages" "${OUT_DIR}"
export TMPDIR="${TMPDIR:-/tmp}"
export NUGET_PACKAGES="${WORK_DIR}/.nuget/packages"
export PATH="${WORK_DIR}/bin:${PATH}"
export CLANG_BIN="/usr/lib/llvm-14/bin/"
export CLANGPDB_BIN="/usr/lib/llvm-14/bin/"

# Ensure venv is active
# shellcheck disable=SC1091
source "${WORK_DIR}/venv/bin/activate"

cd "${MU_DIR}"

NEED_CLEAN=0
if [ "${CLEAN_BUILD}" -eq 1 ] || \
   [ ! -d "Silicon/QC/Sm8750/QcomPkg" ] || \
   [ ! -d "Platforms/PakalaPkg" ] || \
   [ ! -d "Build/PakalaPkg" ]; then
    NEED_CLEAN=1
fi

if [ "${NEED_CLEAN}" -eq 1 ]; then
    echo "[1/6] Clean sync: Silicon/QC/Sm8750, PakalaPkg, Build/PakalaPkg, and src_overlay..."
    rm -rf Silicon/QC/Sm8750/QcomPkg Platforms/PakalaPkg Build/PakalaPkg
    mkdir -p Silicon/QC/Sm8750
    cp -a Silicon/QC/Sm8850/QcomPkg Silicon/QC/Sm8750/QcomPkg
    cp -a "${REPO_WIN}/src_overlay/." .
    rm -rf "${MU_DIR}/patches"
else
    echo "[1/6] Incremental sync: updating changed files from src_overlay (keeping Build/PakalaPkg)..."
    if command -v rsync >/dev/null 2>&1; then
        rsync -a --exclude=patches "${REPO_WIN}/src_overlay/." .
    else
        cp -au "${REPO_WIN}/src_overlay/." .
        rm -rf "${MU_DIR}/patches"
    fi
fi

echo "[2/6] Exporting QcomModulePkg patch..."
mkdir -p "${REPO_WIN}/src_overlay/patches"
git diff Platforms/QcomModulePkg > "${REPO_WIN}/src_overlay/patches/qcom_fastboot_esp_menu.patch" || true

echo "[3/6] Initializing required submodules..."
SUBMODS=(
    "Binaries"
    "Common/MU_OEM_SAMPLE"
    "Common/MU"
    "Features/CONFIG"
    "Features/DFCI"
    "MU_BASECORE"
    "Platforms/OpensslPkg/Library/OpensslLib/openssl"
    "Platforms/MbedTlsPkg/Library/MbedTlsLib/mbedtls"
    "Platforms/CranePkg"
)
NEED_SETUP=0
for sm in "${SUBMODS[@]}"; do
    if [ ! -e "${sm}/.git" ]; then
        NEED_SETUP=1
        break
    fi
done

if [ "${NEED_SETUP}" -eq 1 ]; then
    if ! python3 Platforms/PakalaPkg/PlatformBuildNoSb.py --setup; then
        echo "stuart --setup returned non-zero; falling back to per-submodule init..."
        for sm in "${SUBMODS[@]}"; do
            if [ ! -e "${sm}/.git" ]; then
                git submodule update --init --depth 1 "${sm}" || git submodule update --init "${sm}"
            fi
        done
        # Recursive init for needed nested submodules
        git submodule update --init --recursive --depth 1 MU_BASECORE Common/MU Common/MU_OEM_SAMPLE Features/CONFIG Features/DFCI || \
            git submodule update --init --recursive MU_BASECORE Common/MU Common/MU_OEM_SAMPLE Features/CONFIG Features/DFCI
    fi
fi

echo "[4/6] Running stuart_update (if extdeps missing) and checking BaseTools..."
if [ ! -d "MU_BASECORE/BaseTools/Bin/Mu-Basetools_extdep" ] || [ "${FORCE_UPDATE:-0}" -eq 1 ]; then
    python3 Platforms/PakalaPkg/PlatformBuildNoSb.py --update
fi
if [ ! -x "MU_BASECORE/BaseTools/Source/C/bin/GenFv" ]; then
    make -C MU_BASECORE/BaseTools -j"$(nproc)"
fi

echo "[5/6] Building BootShim (UEFI_BASE=0xFF300000, UEFI_SIZE=0x00400000)..."
if [ "${NEED_CLEAN}" -eq 0 ] && [ -f "BootShim/BootShim.bin" ]; then
    echo "Incremental mode: BootShim/BootShim.bin exists, skipping BootShim rebuild."
else
    chmod +x build_boot_shim.sh
    ./build_boot_shim.sh -b 0xFF300000 -s 0x00400000
fi
ls -la BootShim/BootShim.bin

echo "[6/6] Building PakalaPkg NoSb for lenovo-tb522 (V4 image only)..."
if [ "${NEED_CLEAN}" -eq 1 ]; then
    rm -rf Build/PakalaPkg
fi
python3 Platforms/PakalaPkg/PlatformBuildNoSb.py TARGET=DEBUG TARGET_DEVICE=lenovo-tb522

cp -f Build/PakalaPkg/DEBUG_CLANGPDB/FV/SM8750_EFI.fd "${OUT_DIR}/SM8750_EFI_TB522_NOSB.fd"
if [ -f "Platforms/PakalaPkg/Device/lenovo-tb522/DeviceTreeBlob/Android/android-tb522.dtb" ]; then
    cp -f Platforms/PakalaPkg/Device/lenovo-tb522/DeviceTreeBlob/Android/android-tb522.dtb "${OUT_DIR}/tb522_sm8750_mojito.dtb"
fi

python3 PythonLibs/mkbootimg.py \
    --header_version 4 \
    --kernel Build/PakalaPkg/bootpayload.bin \
    -o Build/PakalaPkg/lenovo-tb522_v4.img \
    --pagesize 4096 \
    --os_version 13.0.0 \
    --os_patch_level 2023-04-01

# Clean stale v3 / revisioned / rm10 outputs
rm -f "${OUT_DIR}"/uefi_tb522_nosb_v3*.img \
      "${OUT_DIR}"/uefi_tb522_nosb_v4_r*.img \
      "${OUT_DIR}/uefi_rm10_repro_v3.img" \
      "${OUT_DIR}/SM8750_EFI_RM10_NOSB.fd" 2>/dev/null || true

cp -f Build/PakalaPkg/lenovo-tb522_v4.img "${OUT_DIR}/uefi_tb522_nosb_v4.img"

if [ "${BUILD_RM10:-0}" -eq 1 ]; then
    python3 Platforms/PakalaPkg/PlatformBuildNoSb.py TARGET=DEBUG TARGET_DEVICE=nubia-rm10
    cp -f Build/PakalaPkg/DEBUG_CLANGPDB/FV/SM8750_EFI.fd "${OUT_DIR}/SM8750_EFI_RM10_NOSB.fd"
    cp -f Build/PakalaPkg/nubia-rm10.img "${OUT_DIR}/uefi_rm10_repro_v3.img"
fi

echo "=== BUILD COMPLETE ==="
ls -lh "${OUT_DIR}"
