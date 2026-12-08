#!/bin/bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
exe="${OMNICON_XENIA_WINDOWS_EXE:-$root/third_party/xenia-windows/xenia_canary.exe}"

fail() {
    echo "Windows Xenia: $*" >&2
    exit 1
}

[[ -f "$exe" && -x "$exe" ]] || fail "Executable not found: $exe"
args=(--gpu=d3d12 --apu=xaudio2 --time_scalar=1 --allow_incompatible_title_update=false)
content_root=""
game=""
for arg in "$@"; do
    case "$arg" in
        --content_root=*) content_root="${arg#--content_root=}" ;;
        --*) fail "Unsupported argument: $arg" ;;
        *) [[ -z "$game" ]] || fail "Expected one game path"; game="$arg" ;;
    esac
done
[[ -n "$content_root" && -d "$content_root" ]] ||
    fail "A shared content directory is required."
[[ -n "$game" && -f "$game" ]] || fail "Game not found: $game"
args+=("--content_root=$(wslpath -w "$content_root")" "--target=$(wslpath -w "$game")")
cd -- "$(dirname -- "$exe")"
exec "$exe" "${args[@]}"
