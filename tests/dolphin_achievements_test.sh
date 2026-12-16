#!/bin/sh
set -eu
root=$1
mkdir -p "$root/scripts" "$root/bin" \
  "$root/saves/dolphin-windows/User/Config" \
  "$root/saves/dolphin-windows/User/GC" \
  "$root/saves/dolphin-windows/User/Wii"
cp scripts/dolphin_windows.sh "$root/scripts/dolphin_windows.sh"
touch "$root/saves/dolphin-windows/User/Config/Dolphin.ini" "$root/game.iso"
cat > "$root/bin/wslpath" <<'EOF'
#!/bin/sh
printf '%s\n' "$2"
EOF
cat > "$root/Dolphin.exe" <<'EOF'
#!/bin/sh
printf '%s\n' "$@" > "$DOLPHIN_TEST_ARGS"
EOF
chmod +x "$root/bin/wslpath" "$root/Dolphin.exe"
export PATH="$root/bin:$PATH"
export OMNICON_DOLPHIN_WINDOWS_EXE="$root/Dolphin.exe"
export DOLPHIN_TEST_ARGS="$root/args"
bash "$root/scripts/dolphin_windows.sh" "$root/game.iso"
grep -Fx -- 'Dolphin.Core.CPUThread=False' "$root/args" >/dev/null
grep -Fx -- '--exec' "$root/args" >/dev/null
bash "$root/scripts/dolphin_windows.sh"
if grep -Fx -- 'Dolphin.Core.CPUThread=False' "$root/args" >/dev/null; then
  echo "The interactive configuration launcher should not force dual core." >&2
  exit 1
fi
