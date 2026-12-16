#!/usr/bin/env bash
set -euo pipefail

if [ "$(uname -sm)" != "Linux x86_64" ]; then
  echo "This installer supports x86-64 Linux. Install Orbis separately and set OMNICON_PS4_PKG_EXTRACTOR." >&2
  exit 1
fi
mkdir -p -- third_party/orbis
destination=third_party/orbis/orbis.AppImage
if [ -e "$destination" ]; then
  echo "Already installed: $destination"
  exit 0
fi
temporary=$(mktemp third_party/orbis/.orbis-download.XXXXXXXX)
trap 'rm -f -- "$temporary"' EXIT
curl --location --fail --silent --show-error \
  'https://github.com/Antti/orbis/releases/download/v0.6.0/orbis-cli-0.6.0-linux-x86_64.AppImage' \
  --output "$temporary"
printf '%s  %s\n' \
  '698328815d4ffc3395bb4364b65095598c06bef34d900ac4bfe5b30fd77efbdd' \
  "$temporary" | sha256sum --check
chmod +x -- "$temporary"
if ! ln -- "$temporary" "$destination"; then
  echo "Could not install $destination (it may already exist)." >&2
  exit 1
fi
echo "Installed $destination"
