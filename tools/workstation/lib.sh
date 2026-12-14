# shellcheck shell=bash disable=SC2034
# Shared helpers for tools/workstation/setup and tools/workstation/uninstall. Sourced, not run.
#
# Everything this project puts on a machine is recorded in one state folder:
#   $MS_STATE/SETUP-LOG.md    what was done, where, which version, when (human-readable)
#   $MS_STATE/installed.tsv   one line per thing setup created: kind<TAB>name<TAB>detail
# uninstall reads installed.tsv and removes exactly those things, newest first.

MS_STATE=${MODDED_SAMPLES_STATE:-$HOME/.modded-samples}
MS_LOG=$MS_STATE/SETUP-LOG.md
MS_INSTALLED=$MS_STATE/installed.tsv
MS_IMAGE=${MODDED_SAMPLES_IMAGE:-modded-samples-dev}
MS_CONTAINER=${MODDED_SAMPLES_CONTAINER:-modded-samples-dev}
MS_HOME_VOLUME=${MODDED_SAMPLES_HOME_VOLUME:-modded-samples-home}
MS_REPO_URL=${MODDED_SAMPLES_REPO_URL:-https://github.com/kingof9x/Model-Samples-mods.git}
MS_FIRMWARE=${MODDED_SAMPLES_FIRMWARE:-$HOME/modded-samples-firmware}

ASSUME_YES=${ASSUME_YES:-0}

now() { date -u +%Y-%m-%dT%H:%M:%SZ; }

log_init() {
    mkdir -p "$MS_STATE"
    touch "$MS_INSTALLED"
    if [ ! -s "$MS_LOG" ]; then
        {
            echo "# modded-samples setup log"
            echo
            echo "Machine: $(uname -n) ($(uname -sr)). Every step setup and uninstall take is listed here."
            echo "uninstall removes what installed.tsv (next to this file) lists, newest first."
            echo
            echo "| When (UTC) | Action | What | Where | Version / detail |"
            echo "| --- | --- | --- | --- | --- |"
        } > "$MS_LOG"
    fi
}

# log ACTION WHAT WHERE DETAIL : one row in SETUP-LOG.md, echoed to the terminal too
log() {
    local row
    row="| $(now) | $1 | $2 | $3 | ${4:-} |"
    echo "$row" >> "$MS_LOG"
    printf '  [log] %s: %s (%s) %s\n' "$1" "$2" "$3" "${4:-}"
}

# record KIND NAME DETAIL : remember that setup created this, so uninstall removes it
record() {
    grep -qxF "$1	$2	$3" "$MS_INSTALLED" 2>/dev/null || printf '%s\t%s\t%s\n' "$1" "$2" "$3" >> "$MS_INSTALLED"
}

recorded() {  # recorded KIND NAME : true when setup created it
    awk -F'\t' -v k="$1" -v n="$2" '$1==k && $2==n {f=1} END {exit !f}' "$MS_INSTALLED" 2>/dev/null
}

# ask "question" [default y|n] : y/n prompt; --yes answers the default (never yes to a "n" default)
ask() {
    local q=$1 def=${2:-n} a
    if [ "$ASSUME_YES" = 1 ]; then [ "$def" = y ]; return; fi
    if [ "$def" = y ]; then q="$q [Y/n] "; else q="$q [y/N] "; fi
    read -r -p "$q" a </dev/tty || a=
    a=${a:-$def}
    [[ $a =~ ^[Yy] ]]
}

say() { printf '\n==> %s\n' "$*"; }
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }

# Docker, or Podman with its docker-compatible CLI.
docker_cmd() {
    if command -v docker >/dev/null 2>&1; then echo docker
    elif command -v podman >/dev/null 2>&1; then echo podman
    fi
}
