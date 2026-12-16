#!/usr/bin/env bash
set -euo pipefail

# Backward-compatible wrapper around scripts/build.sh.
# Preserves legacy env vars: CLEAN_BUILD, BUILD_SOC, TARGET_DEVICE, BUILD_TARGET,
# BUILD_FLAVOR, BUILD_VARIANT, BUILD_MODULE, GENERATE_UPDATE_JSON, BUILD_RM10.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PRIMARY_SPEC="${BUILD_SOC:-sm8750}/${TARGET_DEVICE:-lenovo-tb522}"

bash "${SCRIPT_DIR}/build.sh" --device "${PRIMARY_SPEC}"

if [ "${BUILD_RM10:-0}" -eq 1 ]; then
    CLEAN_BUILD=0 BUILD_MODULE=0 GENERATE_UPDATE_JSON=0 EXPORT_PATCH=0 \
        bash "${SCRIPT_DIR}/build.sh" --device "sm8750/nubia-rm10"
fi
