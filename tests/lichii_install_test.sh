#!/usr/bin/env bash
set -eu
root=$1
mkdir -p "$root/scripts" "$root/third_party" "$root/bin" "$root/home"
cp scripts/install_lichii.sh "$root/scripts/install_lichii.sh"
cat > "$root/bin/curl" <<'EOF'
#!/bin/sh
for last do :; done
printf 'not a release archive' > "$last"
EOF
cat > "$root/bin/unzip" <<'EOF'
#!/bin/sh
touch "$TEST_ROOT/unzip-ran"
EOF
chmod +x "$root/bin/curl" "$root/bin/unzip"
if TEST_ROOT="$root" HOME="$root/home" WSL_INTEROP=test \
    PATH="$root/bin:/usr/bin:/bin" \
    bash "$root/scripts/install_lichii.sh" >"$root/output" 2>&1; then
    echo "Installer accepted an invalid release checksum." >&2
    exit 1
fi
grep -q 'FAILED' "$root/output"
test ! -e "$root/unzip-ran"
test ! -e "$root/third_party/lichii-windows"
