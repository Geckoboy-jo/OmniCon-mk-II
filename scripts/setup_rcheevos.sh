#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
dir=third_party/rcheevos
revision=1433173220a7eaede6a9ed7a18e94117be1821e0
if [ ! -e "$dir" ]; then
  git clone --no-checkout https://github.com/RetroAchievements/rcheevos.git "$dir"
  git -C "$dir" checkout --detach "$revision"
fi
if [ ! -d "$dir/.git" ] || [ "$(git -C "$dir" rev-parse HEAD)" != "$revision" ]; then
  echo "Unexpected rcheevos checkout at $dir; refusing to replace it." >&2
  exit 1
fi
if ! git -C "$dir" diff --quiet HEAD -- include src; then
  echo "The rcheevos source has local changes; refusing to build it." >&2
  exit 1
fi
temp="$(mktemp "$dir/libomnicon_rcheevos.so.tmp.XXXXXX")"
trap 'rm -f -- "$temp"' EXIT HUP INT TERM
cc -std=c99 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -O2 -fPIC -shared \
  -I"$dir/include" "$dir"/src/rhash/aes.c "$dir"/src/rhash/cdreader.c \
  "$dir"/src/rhash/hash.c "$dir"/src/rhash/hash_disc.c \
  "$dir"/src/rhash/hash_encrypted.c "$dir"/src/rhash/hash_rom.c \
  "$dir"/src/rhash/hash_zip.c "$dir"/src/rhash/md5.c \
  "$dir"/src/rc_compat.c "$dir"/src/rc_util.c -o "$temp"
chmod 755 "$temp"
mv -f -- "$temp" "$dir/libomnicon_rcheevos.so"
trap - EXIT HUP INT TERM
