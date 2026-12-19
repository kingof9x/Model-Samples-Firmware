#!/usr/bin/env bash
# Installs the modded-samples toolchain into the current Ubuntu 24.04 system.
# Used by the dev container (tools/workstation/Dockerfile) and by a dedicated WSL distro.
# Every step is appended to $MS_LOG so tools/workstation/uninstall.sh knows what was done.
set -euo pipefail

MS_LOG="${MS_LOG:-/var/log/modded-samples-setup.log}"
VENV="${MS_VENV:-/opt/modded-samples/venv}"
log() { printf '%s  %s\n' "$(date -u +%FT%TZ)" "$*" | tee -a "$MS_LOG"; }

[ "$(id -u)" = 0 ] || { echo "run as root (sudo)"; exit 1; }
mkdir -p "$(dirname "$MS_LOG")"

PKGS=(
  build-essential make git ca-certificates curl ripgrep
  python3 python3-venv python3-pip
  binutils-m68k-linux-gnu gcc-m68k-linux-gnu   # ColdFire (m68k) cross tools
  nodejs npm                                   # web-flasher checks only
)
log "apt install: ${PKGS[*]}"
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends "${PKGS[@]}"

log "python venv at $VENV with unicorn and numpy (emulator proofs)"
python3 -m venv "$VENV"
"$VENV/bin/pip" install -q --upgrade pip
"$VENV/bin/pip" install -q "unicorn==2.1.*" "numpy>=1.26"

log "check: $(m68k-linux-gnu-gcc --version | head -1)"
log "check: unicorn $("$VENV/bin/python" -c 'import unicorn; print(unicorn.__version__)')"
log "done"
