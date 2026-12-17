#!/usr/bin/env bash
set -u
printf '%s\n' "$*" >> "$MOCK_HOME/adb.log"
if [ "$1" = devices ]; then
    printf 'List of devices attached\n'
    if [ -f "$MOCK_HOME/online" ]; then
        if [ -f "$MOCK_HOME/unauthorized" ]; then
            printf 'emulator-5554\tunauthorized\n'
        elif [ -f "$MOCK_HOME/offline" ]; then
            printf 'emulator-5554\toffline\n'
        else
            printf 'emulator-5554\tdevice\n'
        fi
        if [ -f "$MOCK_HOME/recover" ]; then
            rm -f "$MOCK_HOME/offline" "$MOCK_HOME/unauthorized"
        fi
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
if [ "$1" = install ]; then
    [ "$#" -eq 3 ] && [ "$2" = -r ] && [ -f "$3" ] || exit 1
    if [ -f "$MOCK_HOME/fail-install" ]; then
        printf 'Failure [INSTALL_FAILED_UPDATE_INCOMPATIBLE]\n'
    else
        printf 'Performing Streamed Install\nSuccess\r\n'
    fi
    exit 0
fi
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
        if [ -f "$MOCK_HOME/fail-launch" ]; then
            printf '** No activities found to run, monkey aborted.\n'
            exit 0
        fi
        printf 'Events injected: 1\n'
        ;;
    *) exit 1 ;;
esac
