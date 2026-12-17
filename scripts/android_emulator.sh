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
    local devices serial state extra name match="" pending=0
    devices=$(timeout 8 "$adb" devices) || fail "Could not list Android devices."
    while read -r serial state extra; do
        [[ "$serial" =~ ^emulator-[0-9]+$ ]] || continue
        if [ "$state" != device ]; then
            pending=1
            continue
        fi
        name=$(timeout 5 "$adb" -s "$serial" emu avd name 2>/dev/null | tr -d '\r') \
            || fail "Could not identify emulator $serial."
        name="${name%%$'\n'*}"
        [ "$name" = "$avd" ] || continue
        [ -z "$match" ] || fail "More than one emulator uses AVD $avd; close the duplicate."
        match="$serial"
    done <<< "$devices"
    if [ -z "$match" ]; then
        [ "$pending" -eq 0 ] || return 3
        return 2
    fi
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
        if [ "$status" -eq 3 ]; then
            fail "An emulator is offline or unauthorized. Wait for Android to start; accept a USB debugging prompt only if one is shown, then refresh. If the screen stays blank or no prompt appears, the saved AVD state needs troubleshooting. No additional emulator was started."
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
    local serial status pid="" boot i gpu="${OMNICON_ANDROID_GPU:-auto}"
    local -a options=()
    case "$gpu" in
        auto|host|software|swiftshader|swangle|lavapipe) ;;
        *) fail "Invalid OMNICON_ANDROID_GPU; use auto, host, software, swiftshader, swangle or lavapipe." ;;
    esac
    if serial=$(find_serial); then
        :
    else
        status=$?
        if [ "$status" -eq 3 ]; then
            printf '[Android] Waiting for an offline or unauthorized emulator. If no prompt appears or Android stays blank, troubleshoot the saved AVD state; not starting a duplicate.\n' >&2
        elif [ "$status" -ne 2 ]; then
            return "$status"
        else
            [ -x "$emulator" ] || fail "Android emulator not found. Run scripts/install_deps.sh --android."
            if grep -qi microsoft /proc/sys/kernel/osrelease; then
                if [ "$gpu" = auto ]; then
                    gpu=swiftshader
                    printf '[Android] Using SwiftShader graphics on WSL for stability; set OMNICON_ANDROID_GPU=host to test host GPU rendering.\n' >&2
                fi
                options+=(-feature -Vulkan -no-snapshot)
            fi
            options+=(-gpu "$gpu")
            if ! "$emulator" -list-avds | grep -Fx -- "$avd" >/dev/null; then
                fail "AVD $avd not found. Run scripts/install_deps.sh --android."
            fi
            mkdir -p "$HOME/.cache/omnicon" || fail "Could not create Android log directory."
            "$emulator" -avd "$avd" "${options[@]}" 9>&- </dev/null >>"$HOME/.cache/omnicon/android-emulator.log" 2>&1 &
            pid=$!
        fi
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
            [ "$status" -eq 2 ] || [ "$status" -eq 3 ] || return "$status"
        fi
        sleep 2
    done
    fail "AVD $avd is not ready. Check for an offline/unauthorized device with adb devices and accept Android's USB debugging prompt if shown. See $HOME/.cache/omnicon/android-emulator.log."
}

case "${1:-}" in
    list)
        [ "$#" -eq 1 ] || fail "Invalid list arguments."
        list_apps
        ;;
    launch|store|apk)
        action="$1"
        if [ "$action" = launch ]; then
            [ "$#" -eq 2 ] && [[ "$2" =~ ^[A-Za-z0-9_]+(\.[A-Za-z0-9_]+)+$ ]] \
                || fail "Invalid Android package name."
            package="$2"
        elif [ "$action" = apk ]; then
            [ "$#" -eq 2 ] && [[ "${2,,}" == *.apk ]] && [ -f "$2" ] \
                || fail "APK file not found or invalid APK path."
            apk=$(realpath -e -- "$2") || fail "Could not resolve APK path."
            analyzer="${OMNICON_ANDROID_APKANALYZER:-$sdk/cmdline-tools/latest/bin/apkanalyzer}"
            [ -x "$analyzer" ] || fail "APK analyzer not found. Run scripts/install_deps.sh --android."
            package=$(timeout 30 "$analyzer" manifest application-id "$apk" 2>&1) \
                || fail "Could not inspect APK; run scripts/install_deps.sh --android to ensure SDK build tools are installed: $package"
            package="${package//$'\r'/}"
            [[ "$package" =~ ^[A-Za-z0-9_]+(\.[A-Za-z0-9_]+)+$ ]] \
                || fail "APK analyzer returned an invalid package name: $package"
        else
            [ "$#" -eq 1 ] || fail "Invalid store arguments."
        fi
        mkdir -p "$HOME/.cache/omnicon" || fail "Could not create Android lock directory."
        exec 9>"$HOME/.cache/omnicon/android-$avd.lock"
        flock -w 190 9 || fail "Timed out waiting for another Android launch."
        serial=$(start_avd) || exit 1
        if [ "$action" = apk ]; then
            output=$(timeout 180 "$adb" -s "$serial" install -r "$apk" 2>&1) \
                || fail "Could not install APK: $output"
            [[ "$output" != *"Failure"* ]] &&
                grep -qx 'Success' <<< "${output//$'\r'/}" \
                || fail "Could not install APK: $output"
        fi
        if [ "$action" = store ]; then
            output=$(timeout 20 "$adb" -s "$serial" shell am start \
                -a android.intent.action.VIEW -d 'market://search?q=games' \
                -p com.android.vending 2>&1) || fail "Could not open Google Play: $output"
            [[ "$output" == *"Starting:"* && "$output" != *"Error"* &&
               "$output" != *"Exception"* ]] || fail "Google Play could not open: $output"
        else
            output=$(timeout 20 "$adb" -s "$serial" shell monkey -p "$package" \
                -c android.intent.category.LAUNCHER 1) || fail "Could not launch $package."
            [[ "$output" == *"Events injected: 1"* ]] || fail "Could not launch $package: $output"
        fi
        ;;
    *) fail "Usage: android_emulator.sh list|store|launch PACKAGE|apk FILE.apk" ;;
esac
