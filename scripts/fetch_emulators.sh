#!/bin/sh
# Downloads the libretro cores used by the extra consoles, and checks for MAME.
cd "$(dirname "$0")/.." || exit 1
DIR=third_party/libretro
mkdir -p "$DIR" || exit 1
BASE=https://buildbot.libretro.com/nightly/linux/x86_64/latest
CORES=$(tr -d '\r' < scripts/libretro_cores.txt) || exit 1
failed=0
work=$(mktemp -d "$DIR/.download_XXXXXX") || exit 1
trap 'rm -f "$work/core.zip" "$work/core.so"; rmdir "$work"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
for c in $CORES; do
  case "$c" in *[!a-z0-9_]*) echo "Invalid core name: $c" >&2; failed=1; continue ;; esac
  if [ "$(od -An -tx1 -N4 "$DIR/${c}_libretro.so" 2>/dev/null | tr -d ' \n')" = 7f454c46 ]; then continue; fi
  echo "Fetching $c"
  if curl --connect-timeout 20 --max-time 180 -fsSL \
      "$BASE/${c}_libretro.so.zip" -o "$work/core.zip" \
      && unzip -p "$work/core.zip" "${c}_libretro.so" > "$work/core.so" \
      && [ "$(od -An -tx1 -N4 "$work/core.so" | tr -d ' \n')" = 7f454c46 ] \
      && chmod 644 "$work/core.so" \
      && mv -T "$work/core.so" "$DIR/${c}_libretro.so"; then
    echo "Installed $c"
  else
    echo "Failed to install $c; the existing core was preserved." >&2
    failed=1
  fi
done
if [ -x third_party/mame/mame ] || command -v mame >/dev/null 2>&1; then
  echo "MAME found."
else
  echo "MAME not found: install it (apt install mame) or set OMNICON_MAME."
fi
exit "$failed"
