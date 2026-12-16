#!/usr/bin/env bash
set -euo pipefail

helper=$(realpath scripts/ps4_pkg_launch.sh)
root=$(mktemp -d /tmp/omnicon_ps4_pkg_test_XXXXXXXX)
trap 'rm -rf -- "$root"' EXIT
mkdir -p "$root/work" "$root/bin"
export TEST_ROOT="$root"

cat > "$root/bin/orbis" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
case "$1" in
  info) exit 0 ;;
  extract)
    printf '%s\n' "$*" >> "$TEST_ROOT/extractions"
    if [ "${TEST_WAIT_EXTRACTOR:-0}" = 1 ]; then
      touch "$TEST_ROOT/extract-started"
      while [ ! -f "$TEST_ROOT/continue-extract" ]; do sleep 0.05; done
    fi
    if [ "${TEST_INCOMPLETE:-0}" = 1 ]; then
      exit 3
    fi
    while [ "$#" -gt 0 ]; do
      if [ "$1" = --output ]; then
        printf 'boot' > "$2/eboot.bin"
        break
      fi
      shift
    done
    ;;
  *) exit 2 ;;
esac
EOF
cat > "$root/bin/emulator" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$@" > "$TEST_ROOT/launched"
EOF
cat > "$root/bin/wslpath" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' 'C:\Games\eboot.bin'
EOF
chmod +x "$root/bin/orbis" "$root/bin/emulator"
chmod +x "$root/bin/wslpath"
cp "$root/bin/emulator" "$root/bin/emulator.exe"
export PATH="$root/bin:$PATH"
printf 'package' > "$root/game with spaces.pkg"
cd "$root/work"

bash "$helper" "$root/game with spaces.pkg" "$root/bin/orbis" "$root/bin/emulator"
grep -q '^--fullscreen$' "$root/launched"
grep -q '/eboot.bin$' "$root/launched"
[ "$(wc -l < "$root/extractions")" -eq 1 ]
bash "$helper" "$root/game with spaces.pkg" "$root/bin/orbis" "$root/bin/emulator"
[ "$(wc -l < "$root/extractions")" -eq 1 ]
bash "$helper" "$root/game with spaces.pkg" "$root/bin/orbis" "$root/bin/emulator.exe"
grep -Fxq 'C:\Games\eboot.bin' "$root/launched"

printf 'updated' >> "$root/game with spaces.pkg"
printf 'custom passcode' > "$root/passcode"
export OMNICON_PS4_PKG_PASSCODE_FILE="$root/passcode"
bash "$helper" "$root/game with spaces.pkg" "$root/bin/orbis" "$root/bin/emulator"
[ "$(wc -l < "$root/extractions")" -eq 2 ]
grep -Fq -- "--passcode-file $root/passcode" "$root/extractions"

printf 'broken' > "$root/broken.pkg"
rm -f -- "$root/launched"
export TEST_INCOMPLETE=1
exec 9>"$root/failure-ready"
if bash "$helper" "$root/broken.pkg" "$root/bin/orbis" "$root/bin/emulator" 9; then
  echo "Incomplete extraction unexpectedly succeeded" >&2
  exit 1
fi
exec 9>&-
[ ! -e "$root/launched" ]
[ ! -s "$root/failure-ready" ]

unset TEST_INCOMPLETE
unset OMNICON_PS4_PKG_PASSCODE_FILE
printf 'pending' > "$root/pending.pkg"
export TEST_WAIT_EXTRACTOR=1
exec 9>"$root/ready"
bash "$helper" "$root/pending.pkg" "$root/bin/orbis" "$root/bin/emulator" 9 &
helper_pid=$!
for _ in $(seq 1 100); do
  [ -f "$root/extract-started" ] && break
  sleep 0.05
done
[ -f "$root/extract-started" ]
[ ! -s "$root/ready" ]
[ ! -e "$root/launched" ]
touch "$root/continue-extract"
wait "$helper_pid"
exec 9>&-
[ "$(cat "$root/ready")" = R ]
grep -Fxq -- '--fullscreen' "$root/launched"
grep -Fxq -- 'true' "$root/launched"
echo "PS4 package launch tests passed."
