#!/usr/bin/env bash
set -euo pipefail

repo=$PWD
root=$(mktemp -d /tmp/omnicon_setup_deps_XXXXXX)
trap 'rm -rf -- "$root"' EXIT
mkdir -p "$root/scripts" "$root/bin" "$root/third_party/libretro"
cp scripts/fetch_emulators.sh "$root/scripts/"
printf 'one\ntwo\n' > "$root/scripts/libretro_cores.txt"
export HOME="$root"
export PATH="$root/bin:$PATH"
cat > "$root/bin/curl" <<'SH'
#!/bin/sh
while [ "$#" -gt 0 ]; do
  if [ "$1" = -o ]; then shift; printf fixture > "$1"; fi
  shift
done
SH
cat > "$root/bin/unzip" <<'SH'
#!/bin/sh
if [ "$3" = two_libretro.so ] && [ -f "$HOME/fail-two" ]; then
  echo fixture extraction failure >&2
  exit 1
fi
printf '\177ELFfixture'
SH
chmod +x "$root/bin/curl" "$root/bin/unzip"
printf 'preserve-invalid-old-core' > "$root/third_party/libretro/two_libretro.so"
touch "$root/fail-two"
if sh "$root/scripts/fetch_emulators.sh" > "$root/result" 2>&1; then
  echo "Core extraction failure was incorrectly reported as success" >&2
  exit 1
fi
test -s "$root/third_party/libretro/one_libretro.so"
test "$(cat "$root/third_party/libretro/two_libretro.so")" = preserve-invalid-old-core
grep -q "Failed to install two" "$root/result"
rm "$root/fail-two"
sh "$root/scripts/fetch_emulators.sh" > "$root/result" 2>&1
test "$(head -c 4 "$root/third_party/libretro/two_libretro.so")" = $'\177ELF'
test -z "$(find "$root/third_party/libretro" -name '.download_*' -print)"
sh "$root/scripts/fetch_emulators.sh" > "$root/result" 2>&1
! grep -q Fetching "$root/result"
rm "$root/third_party/libretro/two_libretro.so"
mkdir "$root/third_party/libretro/two_libretro.so"
if sh "$root/scripts/fetch_emulators.sh" > "$root/result" 2>&1; then
  echo "A directory was incorrectly accepted as an installed core" >&2
  exit 1
fi
test -z "$(find "$root/third_party/libretro/two_libretro.so" -type f -print)"

source <(sed -n '/^ensure_setup_deps() {$/,/^}$/p' "$repo/scripts/install_deps.sh")
log() { :; }
warn() { printf '%s\n' "$*" >&2; }
have() { [ "$1" != retroarch ]; }
flock() { return 0; }
uname() { printf 'x86_64\n'; }
apt_install() { printf '%s\n' "$*" >> "$root/packages"; return "$install_status"; }
sh() { printf 'fetch\n' >> "$root/fetched"; }
install_status=1
if ensure_setup_deps; then
  echo "Package failure was incorrectly reported as success" >&2
  exit 1
fi
grep -qx retroarch "$root/packages"
test -s "$root/fetched"
install_status=0
ensure_setup_deps
echo "Automatic dependency setup tests passed"
