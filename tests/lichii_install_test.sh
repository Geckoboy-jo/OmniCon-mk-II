#!/usr/bin/env bash
set -eu
root=$1
mkdir -p "$root/scripts" "$root/third_party" "$root/bin" "$root/home"
cp scripts/install_lichii.sh "$root/scripts/install_lichii.sh"
mkdir -p "$root/third_party/lichii-windows"
printf 'old build' > "$root/third_party/lichii-windows/lichii.exe"
printf 'build-715\n' > "$root/third_party/lichii-windows/.omnicon-lichii-build"
mkdir -p "$root/third_party/lichii-windows/user/save"
printf 'portable data' > "$root/third_party/lichii-windows/user/save/keep.dat"
cat > "$root/bin/powershell.exe" <<'EOF'
#!/bin/sh
exit 0
EOF
cat > "$root/bin/curl" <<'EOF'
#!/bin/sh
touch "$TEST_ROOT/curl-ran"
for last do :; done
printf 'not a release archive' > "$last"
EOF
cat > "$root/bin/unzip" <<'EOF'
#!/bin/sh
touch "$TEST_ROOT/unzip-ran"
EOF
chmod +x "$root/bin/curl" "$root/bin/unzip" "$root/bin/powershell.exe"
if TEST_ROOT="$root" HOME="$root/home" WSL_INTEROP=test \
    PATH="$root/bin:/usr/bin:/bin" \
    bash "$root/scripts/install_lichii.sh" >"$root/output" 2>&1; then
    echo "Installer accepted an invalid release checksum." >&2
    exit 1
fi
grep -q 'FAILED' "$root/output"
test ! -e "$root/unzip-ran"
test "$(cat "$root/third_party/lichii-windows/lichii.exe")" = 'old build'
test "$(cat "$root/third_party/lichii-windows/.omnicon-lichii-build")" = 'build-715'
test "$(cat "$root/third_party/lichii-windows/user/save/keep.dat")" = 'portable data'

running="$root/running"
mkdir -p "$running/scripts" "$running/third_party/lichii-windows" \
    "$running/bin" "$running/home"
cp scripts/install_lichii.sh "$running/scripts/install_lichii.sh"
printf 'old build' > "$running/third_party/lichii-windows/lichii.exe"
printf 'build-715\n' > "$running/third_party/lichii-windows/.omnicon-lichii-build"
cp "$root/bin/curl" "$running/bin/curl"
cp "$root/bin/unzip" "$running/bin/unzip"
cat > "$running/bin/powershell.exe" <<'EOF'
#!/bin/sh
exit 1
EOF
chmod +x "$running/bin/powershell.exe"
if TEST_ROOT="$running" HOME="$running/home" WSL_INTEROP=test \
    PATH="$running/bin:/usr/bin:/bin" \
    bash "$running/scripts/install_lichii.sh" >"$running/output" 2>&1; then
    echo "Installer allowed an update while Lichii was running." >&2
    exit 1
fi
grep -q 'Close Lichii before updating' "$running/output"
test ! -e "$running/curl-ran"

latest="$root/latest"
mkdir -p "$latest/scripts" "$latest/third_party/lichii-windows" \
    "$latest/bin" "$latest/home"
cp scripts/install_lichii.sh "$latest/scripts/install_lichii.sh"
touch "$latest/third_party/lichii-windows/lichii.exe"
printf 'build-731\n' > "$latest/third_party/lichii-windows/.omnicon-lichii-build"
cp "$root/bin/curl" "$latest/bin/curl"
cp "$root/bin/unzip" "$latest/bin/unzip"
cp "$root/bin/powershell.exe" "$latest/bin/powershell.exe"
chmod +x "$latest/bin/powershell.exe"
if TEST_ROOT="$latest" HOME="$latest/home" WSL_INTEROP=test \
    PATH="$latest/bin:/usr/bin:/bin" \
    bash "$latest/scripts/install_lichii.sh" >"$latest/output" 2>&1; then
    test ! -e "$latest/curl-ran"
else
    cat "$latest/output" >&2
    exit 1
fi

upgrade="$root/upgrade"
mkdir -p "$upgrade/scripts" "$upgrade/third_party/lichii-windows" \
    "$upgrade/bin" "$upgrade/home"
cp scripts/install_lichii.sh "$upgrade/scripts/install_lichii.sh"
printf 'old build' > "$upgrade/third_party/lichii-windows/lichii.exe"
printf 'build-715\n' > "$upgrade/third_party/lichii-windows/.omnicon-lichii-build"
cat > "$upgrade/bin/curl" <<'EOF'
#!/bin/sh
for last do :; done
printf 'verified release archive' > "$last"
EOF
cp "$root/bin/powershell.exe" "$upgrade/bin/powershell.exe"
cat > "$upgrade/bin/sha256sum" <<'EOF'
#!/bin/sh
printf 'mock release checksum verified\n'
EOF
cat > "$upgrade/bin/unzip" <<'EOF'
#!/bin/sh
while [ "$#" -gt 0 ]; do
    if [ "$1" = -d ]; then
        destination=$2
        shift 2
    else
        shift
    fi
done
mkdir -p "$destination"
printf 'new build' > "$destination/lichii.exe"
EOF
chmod +x "$upgrade/bin/curl" "$upgrade/bin/powershell.exe" \
    "$upgrade/bin/sha256sum" "$upgrade/bin/unzip"
TEST_ROOT="$upgrade" HOME="$upgrade/home" WSL_INTEROP=test \
    PATH="$upgrade/bin:/usr/bin:/bin" \
    bash "$upgrade/scripts/install_lichii.sh" >"$upgrade/output" 2>&1
test "$(cat "$upgrade/third_party/lichii-windows/lichii.exe")" = 'new build'
test "$(cat "$upgrade/third_party/lichii-windows/.omnicon-lichii-build")" = 'build-731'
if find "$upgrade/third_party" -maxdepth 1 -name '.lichii-backup-*' | grep -q .; then
    echo "Installer left a backup after a successful upgrade." >&2
    exit 1
fi
