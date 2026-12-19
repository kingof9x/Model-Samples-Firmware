#!/usr/bin/env bash
# Sets up a modded-samples dev machine (Linux, macOS or WSL) using a container,
# so nothing but the image, one firmware folder and a log is added to the machine.
#   tools/workstation/setup.sh
# Undo everything with tools/workstation/uninstall.sh
set -euo pipefail

REPO="$(cd "$(dirname "$0")/../.." && pwd)"
STATE="$HOME/.modded-samples"
LOG="$STATE/SETUP-LOG.md"
FW="$HOME/modded-samples-firmware"
IMAGE="modded-samples-dev"

mkdir -p "$STATE"
[ -f "$LOG" ] || printf '# modded-samples setup log\n\nEverything setup.sh added, so uninstall.sh can remove it.\n\n' > "$LOG"
log() { printf -- '- %s  %s\n' "$(date -u +%FT%TZ)" "$*" | tee -a "$LOG"; }

if command -v docker >/dev/null 2>&1; then ENGINE=docker
elif command -v podman >/dev/null 2>&1; then ENGINE=podman
else
  echo "Install Docker Desktop (Windows/macOS) or docker/podman (Linux) first, then run this again."
  exit 1
fi
log "container engine: $ENGINE (already installed, not removed by uninstall)"

if [ ! -d "$FW" ]; then
  mkdir -p "$FW"
  log "created firmware folder $FW (put model-samples_OS1.13.syx here; never in the repo)"
fi
echo "FW=$FW" > "$STATE/state.env"
echo "IMAGE=$IMAGE" >> "$STATE/state.env"
echo "ENGINE=$ENGINE" >> "$STATE/state.env"
echo "REPO=$REPO" >> "$STATE/state.env"

log "building image $IMAGE"
"$ENGINE" build -t "$IMAGE" -f "$REPO/tools/workstation/Dockerfile" "$REPO"

cat > "$STATE/shell" <<SH
#!/usr/bin/env bash
# Opens a shell in the dev container with the repo at /work and the firmware folder read-only at /firmware.
exec $ENGINE run --rm -it --label modded-samples=1 -v "$REPO:/work" -v "$FW:/firmware:ro" $IMAGE "\${@:-bash}"
SH
chmod +x "$STATE/shell"
log "created $STATE/shell (run it to work inside the container)"

echo
echo "Done. Next:"
echo "  1. Put model-samples_OS1.13.syx in $FW"
echo "  2. Run $STATE/shell, then: make render"
