#!/bin/bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
exe="${OMNICON_DOLPHIN_WINDOWS_EXE:-$root/third_party/dolphin-windows/Dolphin-x64/Dolphin.exe}"
user="$root/saves/dolphin-windows/User"

fail() {
    echo "Windows Dolphin: $*" >&2
    echo "Run scripts/setup_dolphin_windows.ps1 from Windows PowerShell." >&2
    exit 1
}

if (( $# > 1 )); then
    fail "Expected one game path, or no arguments to configure Dolphin."
fi
case "$exe" in
    [A-Za-z]:\\*|[A-Za-z]:/*) exe="$(wslpath -u "$exe")" ;;
esac
[[ -f "$exe" && -x "$exe" ]] || fail "Dolphin.exe not found or executable: $exe"
[[ -f "$user/Config/Dolphin.ini" && -d "$user/GC" && -d "$user/Wii" ]] ||
    fail "The native profile or shared save folders are missing: $user"
if (( $# == 1 )); then
    [[ -f "$1" ]] || fail "Game not found: $1"
fi

# Keep the Linux lock owner alive while WSL waits for the Windows process.
exec 9>"$user/.omnicon.lock"
flock --nonblock 9 || fail "Dolphin is already running. Close it before launching another game."
args=(--user "$(wslpath -w "$user")" --video_backend D3D
      --config Dolphin.DSP.Backend=Cubeb)
if (( $# == 1 )); then
    args+=(--config Dolphin.Display.Fullscreen=True
           --config Dolphin.Core.CPUThread=False
           --batch --exec "$(wslpath -w "$1")")
fi
"$exe" "${args[@]}"
