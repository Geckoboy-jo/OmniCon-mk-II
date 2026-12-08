#!/usr/bin/env bash
set -uo pipefail

fail() { printf '[Android] %s\n' "$*" >&2; exit 1; }

sdk="${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/.local/share/omnicon/android-sdk}}"
adb="${OMNICON_ANDROID_ADB:-$sdk/platform-tools/adb}"
emulator="${OMNICON_ANDROID_EMULATOR:-$sdk/emulator/emulator}"
avd="${OMNICON_ANDROID_AVD:-OmniCon}"
[[ "$avd" =~ ^[A-Za-z0-9_.-]+$ ]] || fail "Invalid AVD name."
[ -x "$adb" ] || fail "Android SDK adb not found. Run scripts/install_deps.sh --android."

find_serial() {
    local devices serial state extra name match=""
    devices=$(timeout 8 "$adb" devices) || fail "Could not list Android devices."
    while read -r serial state extra; do
        [[ "$serial" =~ ^emulator-[0-9]+$ && "$state" == device ]] || continue
        name=$(timeout 5 "$adb" -s "$serial" emu avd name 2>/dev/null | tr -d '\r') \
            || fail "Could not identify emulator $serial."
        name="${name%%$'\n'*}"
        [ "$name" = "$avd" ] || continue
        [ -z "$match" ] || fail "More than one emulator uses AVD $avd; close the duplicate."
        match="$serial"
    done <<< "$devices"
    [ -n "$match" ] || return 2
    printf '%s\n' "$match"
}

list_apps() {
    local serial packages activities line package status
    if serial=$(find_serial); then
        :
    else
        status=$?
        if [ "$status" -eq 2 ]; then
            fail "AVD $avd is not running. Select the Android + card, then press F5 or X to refresh."
        fi
        return "$status"
    fi
    packages=$(timeout 20 "$adb" -s "$serial" shell pm list packages -3) \
        || fail "Could not list installed Android apps."
    activities=$(timeout 20 "$adb" -s "$serial" shell cmd package query-activities \
        --components -a android.intent.action.MAIN -c android.intent.category.LAUNCHER) \
        || fail "Could not list launchable Android apps."
    [[ "$packages" != *"Error:"* && "$packages" != *"Exception"* &&
       "$activities" != *"Error:"* && "$activities" != *"Exception"* ]] \
        || fail "Android package manager returned an error."
    declare -A installed=()
    while IFS= read -r line; do
        line="${line%$'\r'}"
        package="${line#package:}"
        if [[ "$line" == package:* && "$package" =~ ^[A-Za-z0-9_]+(\.[A-Za-z0-9_]+)+$ ]]; then
            installed["$package"]=1
        fi
    done <<< "$packages"
    while IFS= read -r line; do
        line="${line%$'\r'}"
        [[ "$line" == */* ]] || continue
        package="${line%%/*}"
        [[ "$package" =~ ^[A-Za-z0-9_]+(\.[A-Za-z0-9_]+)+$ ]] || continue
        if [ -n "${installed[$package]+present}" ]; then
            printf '%s\n' "$package"
        fi
    done <<< "$activities" | LC_ALL=C sort -u
}

start_avd() {
    local serial status pid="" boot i
    if serial=$(find_serial); then
        :
    else
        status=$?
        [ "$status" -eq 2 ] || return "$status"
        [ -x "$emulator" ] || fail "Android emulator not found. Run scripts/install_deps.sh --android."
        if ! "$emulator" -list-avds | grep -Fx -- "$avd" >/dev/null; then
            fail "AVD $avd not found. Run scripts/install_deps.sh --android."
        fi
        mkdir -p "$HOME/.cache/omnicon" || fail "Could not create Android log directory."
        "$emulator" -avd "$avd" 9>&- </dev/null >>"$HOME/.cache/omnicon/android-emulator.log" 2>&1 &
        pid=$!
    fi
    for ((i=0; i<90; ++i)); do
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
            fail "Emulator exited. See $HOME/.cache/omnicon/android-emulator.log."
        fi
        if serial=$(find_serial); then
            boot=$(timeout 5 "$adb" -s "$serial" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r') || boot=""
            if [ "$boot" = 1 ]; then
                printf '%s\n' "$serial"
                return 0
            fi
        else
            status=$?
            [ "$status" -eq 2 ] || return "$status"
        fi
        sleep 2
    done
    fail "AVD $avd did not finish booting; see $HOME/.cache/omnicon/android-emulator.log."
}

case "${1:-}" in
    list)
        [ "$#" -eq 1 ] || fail "Invalid list arguments."
        list_apps
        ;;
    launch|store)
        action="$1"
        if [ "$action" = launch ]; then
            [ "$#" -eq 2 ] && [[ "$2" =~ ^[A-Za-z0-9_]+(\.[A-Za-z0-9_]+)+$ ]] \
                || fail "Invalid Android package name."
        else
            [ "$#" -eq 1 ] || fail "Invalid store arguments."
        fi
        mkdir -p "$HOME/.cache/omnicon" || fail "Could not create Android lock directory."
        exec 9>"$HOME/.cache/omnicon/android-$avd.lock"
        flock -w 190 9 || fail "Timed out waiting for another Android launch."
        serial=$(start_avd) || exit 1
        if [ "$action" = store ]; then
            output=$(timeout 20 "$adb" -s "$serial" shell am start \
                -a android.intent.action.VIEW -d 'market://search?q=games' \
                -p com.android.vending 2>&1) || fail "Could not open Google Play: $output"
            [[ "$output" == *"Starting:"* && "$output" != *"Error"* &&
               "$output" != *"Exception"* ]] || fail "Google Play could not open: $output"
        else
            output=$(timeout 20 "$adb" -s "$serial" shell monkey -p "$2" \
                -c android.intent.category.LAUNCHER 1) || fail "Could not launch $2."
            [[ "$output" == *"Events injected: 1"* ]] || fail "Could not launch $2: $output"
        fi
        ;;
    *) fail "Usage: android_emulator.sh list|store|launch PACKAGE" ;;
esac
