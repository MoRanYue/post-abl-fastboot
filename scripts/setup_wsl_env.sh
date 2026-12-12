#!/usr/bin/env bash
set -euo pipefail

WORK="${WORK_DIR:-$HOME/edkii_tb522_work}"
export TMPDIR="${TMPDIR:-/tmp}"
export NUGET_PACKAGES="${WORK}/.nuget/packages"
mkdir -p "${WORK}" "${WORK}/bin" "${NUGET_PACKAGES}"

# 1. Provision nuget.exe wrapper
if [ ! -f "${WORK}/bin/nuget.exe" ]; then
  curl -fsSL -o "${WORK}/bin/nuget.exe" https://dist.nuget.org/win-x86-commandline/latest/nuget.exe
fi
cat > "${WORK}/bin/nuget" << EOF
#!/usr/bin/env bash
exec /usr/bin/mono "${WORK}/bin/nuget.exe" "\$@"
EOF
chmod +x "${WORK}/bin/nuget"
export PATH="${WORK}/bin:${PATH}"

# 2. Provision clean Python 3.11 venv
if [ ! -f "${WORK}/venv/.ok" ]; then
  rm -rf "${WORK}/venv"
  if python3.11 -m venv "${WORK}/venv" 2>/dev/null; then
    echo "Created python3.11 venv with ensurepip"
  else
    echo "Creating python3.11 venv without ensurepip and bootstrapping pip..."
    python3.11 -m venv --without-pip "${WORK}/venv"
    curl -fsSL -o /tmp/get-pip.py https://bootstrap.pypa.io/get-pip.py
    "${WORK}/venv/bin/python3" /tmp/get-pip.py
  fi
  touch "${WORK}/venv/.ok"
fi

set +u
# shellcheck disable=SC1091
source "${WORK}/venv/bin/activate"
set -u
echo "Using python: $(which python3) ($(python3 --version))"
echo "Using pip: $(which pip)"

# 3. Clone Project-Aloha/mu_aloha_platforms & CodeLinaro ABL baseline
cd "${WORK}"
if [ ! -d "${WORK}/mu_aloha_platforms/.git" ]; then
  git clone --depth 1 https://github.com/Project-Aloha/mu_aloha_platforms.git
fi

CLO_ABL_TAG="${CLO_ABL_TAG:-KERNEL.PLATFORM.4.0.r1-15000-kernel.0}"
if [ ! -d "${WORK}/clo_abl_edk2/QcomModulePkg" ]; then
  rm -rf "${WORK}/clo_abl_edk2"
  GIT_TERMINAL_PROMPT=0 git clone --depth 1 --branch "${CLO_ABL_TAG}" \
    https://git.codelinaro.org/clo/la/abl/tianocore/edk2.git "${WORK}/clo_abl_edk2"
fi

cd "${WORK}/mu_aloha_platforms"
git config --global --add safe.directory '*'
pip install --upgrade -r pip-requirements.txt

echo "=== Submodules status ==="
git submodule status
echo "=== Setup WSL env complete (${WORK}) ==="
