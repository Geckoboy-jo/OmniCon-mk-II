#!/usr/bin/env bash
set -eu

test_dir="$1"
installer="$test_dir/install_deps_test.sh"
awk '
    index($0, "[ \"$DO_BUILD\" -eq 1 ]") == 1 {
        print "ensure_build_deps() { :; }"
        print "ensure_runtime_deps() { :; }"
        found++
    }
    { print }
    END { if (found != 1) exit 1 }
' scripts/install_deps.sh > "$installer"

: > "$MOCK_HOME/setup.log"
bash "$installer"
bash "$installer" --all
test "$(grep -c '^sdkmanager ' "$MOCK_HOME/setup.log")" -eq 2
test "$(grep -c '^avdmanager ' "$MOCK_HOME/setup.log" || true)" -eq 0

bash "$installer" --build
bash "$installer" --runtime
test "$(grep -c '^sdkmanager ' "$MOCK_HOME/setup.log")" -eq 2
