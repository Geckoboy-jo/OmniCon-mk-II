#!/usr/bin/env bash
set -u
printf '%s\n' "$*" >> "$MOCK_HOME/adb.log"
if [ "$1" = devices ]; then
    printf 'List of devices attached\n'
    if [ -f "$MOCK_HOME/online" ]; then
        printf 'emulator-5554\tdevice\n'
    fi
    printf 'emulator-5556\tdevice\nphysical-device\tdevice\n'
    exit 0
fi
[ "$1" = -s ] || exit 1
serial="$2"
shift 2
if [ "$1 $2 $3" = "emu avd name" ]; then
    [ ! -f "$MOCK_HOME/fail-identify" ] || exit 1
    if [ "$serial" = emulator-5554 ]; then
        printf 'OmniCon\r\nOK\r\n'
    else
        printf 'OtherAVD\r\nOK\r\n'
    fi
    exit 0
fi
[ "$serial" = emulator-5554 ] || exit 1
case "$*" in
    "shell getprop sys.boot_completed") printf '1\r\n' ;;
    "shell pm list packages -3")
        [ ! -f "$MOCK_HOME/fail-list" ] || exit 1
        printf 'package:com.example.first\r\npackage:com.example.second\r\npackage:com.example.background\r\n'
        ;;
    "shell cmd package query-activities --components -a android.intent.action.MAIN -c android.intent.category.LAUNCHER")
        printf 'com.example.first/.Main\r\ncom.example.second/.Start\r\ncom.example.first/.Other\r\ncom.android.settings/.Main\r\n'
        ;;
    "shell am start "*)
        if [ -f "$MOCK_HOME/fail-store" ]; then
            printf 'Error: Activity not started\n'
            exit 0
        fi
        printf 'Starting: Intent\n'
        ;;
    "shell monkey -p com.example.first -c android.intent.category.LAUNCHER 1")
        printf 'Events injected: 1\n'
        ;;
    *) exit 1 ;;
esac
