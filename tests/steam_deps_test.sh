#!/usr/bin/env bash
set -euo pipefail

source <(sed -n '/^ensure_steam_deps() {$/,/^}$/p' scripts/install_deps.sh)

log() { :; }
warn() { printf '%s\n' "$*" >&2; }
windows_steam_root() { return 1; }
have() { [ "$1" = steam ]; }
steamvr_installed() { return 1; }
install_steam() { return 1; }
install_steamvr() { queued=1; }

queued=0
export OMNICON_DEFER_STEAMVR=1
ensure_steam_deps
test "$queued" -eq 0

unset OMNICON_DEFER_STEAMVR
ensure_steam_deps
test "$queued" -eq 1
