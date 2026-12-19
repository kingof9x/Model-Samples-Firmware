#!/usr/bin/env bash
# Removes everything tools/workstation/setup.sh added. Asks before deleting anything
# that holds your files. Refuses to run while the repo has work that isn't on GitHub.
#   tools/workstation/uninstall.sh [--yes]
set -euo pipefail

STATE="$HOME/.modded-samples"
YES="${1:-}"
[ -f "$STATE/state.env" ] || { echo "Nothing to uninstall: $STATE/state.env not found."; exit 0; }
# shellcheck disable=SC1091
. "$STATE/state.env"

ask() { [ "$YES" = "--yes" ] && return 0; read -r -p "$1 [y/N] " a; [ "$a" = y ] || [ "$a" = Y ]; }

if [ -d "$REPO/.git" ]; then
  cd "$REPO"
  if [ -n "$(git status --porcelain)" ]; then
    echo "The repo at $REPO has uncommitted changes. Commit and push them first."; exit 1
  fi
  git fetch -q origin || true
  if git log --branches --not --remotes --oneline | grep -q .; then
    echo "The repo at $REPO has commits that are not on GitHub. Push them first."; exit 1
  fi
fi

echo "Removing containers and image $IMAGE"
ids="$("$ENGINE" ps -aq --filter label=modded-samples=1 || true)"
[ -n "$ids" ] && "$ENGINE" rm -f $ids >/dev/null
"$ENGINE" rmi -f "$IMAGE" >/dev/null 2>&1 || true
"$ENGINE" image prune -f >/dev/null 2>&1 || true

if [ -d "$FW" ] && ask "Delete the firmware folder $FW (your copy of the stock OS)?"; then
  rm -rf "$FW"
fi
if [ -d "$REPO" ] && ask "Delete the repo clone $REPO? (Everything is on GitHub.)"; then
  rm -rf "$REPO"
fi
echo "Removing $STATE"
rm -rf "$STATE"
echo "Done. $ENGINE itself was already installed before setup, so it was left in place."
