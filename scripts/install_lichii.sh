#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."

if [ -n "${OMNICON_SWITCH2_LAUNCHER:-}" ]; then
    echo "[deps] Lichii launcher is configured; skipping installation."
    exit 0
fi

if command -v lichii >/dev/null || [ -x "$HOME/.local/bin/lichii" ]; then
    echo "[deps] Lichii is already installed."
    exit 0
fi

if [ "$(uname -s)" != Linux ] || [ "$(uname -m)" != x86_64 ]; then
    echo "[deps] Install Lichii manually for this platform and set OMNICON_SWITCH2_LAUNCHER." >&2
    exit 1
fi

release=https://github.com/zortos293/Lichii/releases/download/build-650
if [ -n "${WSL_INTEROP:-}" ]; then
    target=third_party/lichii-windows
    if [ -f "$target/lichii.exe" ]; then
        echo "[deps] Lichii is already installed in $target."
        exit 0
    fi
    if [ -e "$target" ]; then
        echo "[deps] $target already exists without lichii.exe; inspect it before installing." >&2
        exit 1
    fi
    command -v unzip >/dev/null || { echo "[deps] unzip is required for Lichii." >&2; exit 1; }
    asset=lichii-windows-x86_64.zip
    digest=87ae2f2aaae294a5b2dda3a5eacdc5df49281f6997f497b4fbdbc448cf6177d6
else
    glibc=$(ldd --version | head -n1 | grep -oE '[0-9]+\.[0-9]+$')
    if [ -z "$glibc" ] || [ "$(printf '%s\n2.39\n' "$glibc" | sort -V | head -n1)" != 2.39 ]; then
        echo "[deps] Lichii needs glibc 2.39 or newer; install it manually on a supported system." >&2
        exit 1
    fi
    target="$HOME/.local/bin/lichii"
    asset=lichii-linux-x86_64.AppImage
    digest=cb3927b245f9f9d8f030dde6055942de4d14a11f16242a315f8e9e1dddc8359e
fi

command -v curl >/dev/null || { echo "[deps] curl is required for Lichii." >&2; exit 1; }
command -v sha256sum >/dev/null || { echo "[deps] sha256sum is required for Lichii." >&2; exit 1; }
archive=$(mktemp)
trap 'rm -f -- "$archive"' EXIT
echo "[deps] Downloading official Lichii build-650 ($asset)..."
curl -fL --retry 2 "$release/$asset" -o "$archive"
printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -

if [ -n "${WSL_INTEROP:-}" ]; then
    staging=$(mktemp -d third_party/.lichii-install-XXXXXXXX)
    if ! unzip -q "$archive" -d "$staging" || [ ! -f "$staging/lichii.exe" ]; then
        echo "[deps] Lichii extraction failed; inspect $staging before retrying." >&2
        exit 1
    fi
    mv -T -- "$staging" "$target"
else
    mkdir -p "$HOME/.local/bin"
    chmod +x "$archive"
    mv -n -- "$archive" "$target"
    if [ -e "$archive" ]; then
        echo "[deps] $target already exists; refusing to overwrite it." >&2
        exit 1
    fi
fi
echo "[deps] Installed Lichii to $target."
