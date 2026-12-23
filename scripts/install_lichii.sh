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

build=build-731
release="https://github.com/zortos293/Lichii/releases/download/$build"
if [ -n "${WSL_INTEROP:-}" ]; then
    target=third_party/lichii-windows
    marker="$target/.omnicon-lichii-build"
    if [ -f "$target/lichii.exe" ] &&
        [ "$(cat "$marker" 2>/dev/null || true)" = "$build" ]; then
        echo "[deps] Lichii $build is already installed in $target."
        exit 0
    fi
    if [ -e "$target" ] && [ ! -f "$target/lichii.exe" ]; then
        echo "[deps] $target already exists without lichii.exe; inspect it before installing." >&2
        exit 1
    fi
    if [ -f "$target/lichii.exe" ]; then
        command -v powershell.exe >/dev/null || {
            echo "[deps] PowerShell is required to check whether Lichii is running." >&2
            exit 1
        }
        if ! powershell.exe -NoProfile -Command \
            'if (Get-Process -Name lichii -ErrorAction SilentlyContinue) { exit 1 }' \
            >/dev/null 2>&1; then
            echo "[deps] Close Lichii before updating its bundled installation." >&2
            exit 1
        fi
    fi
    command -v unzip >/dev/null || { echo "[deps] unzip is required for Lichii." >&2; exit 1; }
    asset=lichii-windows-x86_64-pgo.zip
    digest=7c0c113930cdead0d21fdd58b9696529919a27735348eb7ba0d69721c7d5ae8f
else
    glibc=$(ldd --version | head -n1 | grep -oE '[0-9]+\.[0-9]+$')
    if [ -z "$glibc" ] || [ "$(printf '%s\n2.39\n' "$glibc" | sort -V | head -n1)" != 2.39 ]; then
        echo "[deps] Lichii needs glibc 2.39 or newer; install it manually on a supported system." >&2
        exit 1
    fi
    target="$HOME/.local/bin/lichii"
    asset=lichii-linux-x86_64-pgo.AppImage
    digest=6e001f3c631486909941598bc70608923d9e45ca70cb633ccf806b02ba3e758b
fi

command -v curl >/dev/null || { echo "[deps] curl is required for Lichii." >&2; exit 1; }
command -v sha256sum >/dev/null || { echo "[deps] sha256sum is required for Lichii." >&2; exit 1; }
archive=$(mktemp)
trap 'rm -f -- "$archive"' EXIT
echo "[deps] Downloading official Lichii $build PGO build ($asset)..."
curl -fL --retry 2 "$release/$asset" -o "$archive"
printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -

if [ -n "${WSL_INTEROP:-}" ]; then
    staging=$(mktemp -d third_party/.lichii-install-XXXXXXXX)
    if ! unzip -q "$archive" -d "$staging" || [ ! -f "$staging/lichii.exe" ]; then
        echo "[deps] Lichii extraction failed; inspect $staging before retrying." >&2
        exit 1
    fi
    if [ -e "$target/user" ] || [ -L "$target/user" ]; then
        cp -a "$target/user" "$staging/"
    fi
    backup=""
    if [ -e "$target" ]; then
        backup=$(mktemp -d third_party/.lichii-backup-XXXXXXXX)
        rmdir "$backup"
        mv -T -- "$target" "$backup"
    fi
    if ! mv -T -- "$staging" "$target"; then
        if [ -n "$backup" ]; then
            mv -T -- "$backup" "$target"
        fi
        echo "[deps] Could not replace the bundled Lichii installation." >&2
        exit 1
    fi
    printf '%s\n' "$build" > "$target/.omnicon-lichii-build"
    if [ -n "$backup" ]; then
        case "$backup" in
            third_party/.lichii-backup-*) rm -rf -- "$backup" ;;
            *) echo "[deps] Refusing to remove unexpected backup path: $backup" >&2; exit 1 ;;
        esac
    fi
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
