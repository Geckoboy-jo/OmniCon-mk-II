#!/usr/bin/env bash
set -euo pipefail

if [ "$#" -lt 3 ] || [ "$#" -gt 4 ]; then
  echo "[PS4] Usage: ps4_pkg_launch.sh PACKAGE EXTRACTOR EMULATOR [READY_FD]" >&2
  exit 2
fi

package=$(realpath -e -- "$1")
extractor=$2
emulator=$3
ready_fd=${4:-}
if [[ -n "$ready_fd" && ! "$ready_fd" =~ ^[0-9]+$ ]]; then
  echo "[PS4] Invalid launch notification descriptor." >&2
  exit 2
fi
if [ ! -f "$package" ]; then
  echo "[PS4] Package is not a regular file: $package" >&2
  exit 1
fi

mkdir -p -- saves/ps4/installed
root=$(realpath -e -- saves/ps4/installed)
identity=$(stat -Lc '%d:%i:%s:%y:%z' -- "$package")
key=$(printf '%s\0%s' "$package" "$identity" | sha256sum)
key=${key%% *}
destination="$root/$key"
exec {lock_fd}>"$root/$key.lock"
flock -x "$lock_fd"

if [ -L "$destination" ]; then
  echo "[PS4] Refusing a symlinked installation directory: $destination" >&2
  exit 1
fi
if [ -e "$destination" ]; then
  if [ ! -f "$destination/.omnicon-ps4-pkg" ] ||
     [ -L "$destination/.omnicon-ps4-pkg" ] ||
     [ ! -s "$destination/eboot.bin" ] || [ -L "$destination/eboot.bin" ]; then
    echo "[PS4] Existing package installation is incomplete: $destination" >&2
    exit 1
  fi
else
  staging=$(mktemp -d "$root/.extract.XXXXXXXX")
  cleanup() {
    if [ -n "${staging:-}" ] && [ -d "$staging" ] && [ ! -L "$staging" ]; then
      rm -rf -- "$staging"
    fi
  }
  trap cleanup EXIT

  passcode_args=()
  if [ -n "${OMNICON_PS4_PKG_PASSCODE_FILE:-}" ]; then
    passcode_args=(--passcode-file "$OMNICON_PS4_PKG_PASSCODE_FILE")
  else
    # Many homebrew FPKGs use the public all-zero default passcode.
    umask 077
    passcode_file="$staging/.omnicon-test-passcode"
    printf '%032d' 0 > "$passcode_file"
    if "$extractor" info "$package" --passcode-file "$passcode_file" --json \
        >/dev/null 2>&1; then
      passcode_args=(--passcode-file "$passcode_file")
    else
      echo "[PS4] Standard FPKG passcode did not match; trying without it." >&2
      rm -f -- "$passcode_file"
    fi
  fi

  echo "[PS4] Extracting $package; this may take a while." >&2
  if ! "$extractor" extract "$package" --output "$staging" "${passcode_args[@]}"; then
    echo "[PS4] Package extraction failed or was incomplete; not launching." >&2
    exit 1
  fi
  if [ "$(stat -Lc '%d:%i:%s:%y:%z' -- "$package")" != "$identity" ]; then
    echo "[PS4] Package changed during extraction; not launching." >&2
    exit 1
  fi
  if [ -n "${passcode_file:-}" ]; then
    rm -f -- "$passcode_file"
  fi
  if [ ! -s "$staging/eboot.bin" ] || [ -L "$staging/eboot.bin" ]; then
    echo "[PS4] Extracted package has no usable base-game eboot.bin." >&2
    exit 1
  fi
  if [ -e "$staging/.omnicon-ps4-pkg" ] || [ -L "$staging/.omnicon-ps4-pkg" ]; then
    echo "[PS4] Package conflicts with the installation marker." >&2
    exit 1
  fi
  printf '%s\n' "complete" > "$staging/.omnicon-ps4-pkg"
  mv -T -n -- "$staging" "$destination"
  if [ -e "$staging" ]; then
    echo "[PS4] Installation destination appeared concurrently; not overwriting." >&2
    exit 1
  fi
  staging=
  echo "[PS4] Package extracted to $destination" >&2
fi

game="$destination/eboot.bin"
case "${emulator,,}" in
  *.exe) game=$(wslpath -w -- "$game") ;;
esac
echo "[PS4] Starting shadPS4 with $game" >&2
if [ -n "$ready_fd" ]; then
  trap '' PIPE
  if ! printf R >&"$ready_fd"; then
    echo "[PS4] Could not notify the library that shadPS4 is starting." >&2
  fi
  exec {ready_fd}>&-
  trap - PIPE
fi
exec "$emulator" --fullscreen true "$game"
