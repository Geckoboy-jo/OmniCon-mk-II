#!/usr/bin/env bash
set -u
if [ "$1" = -list-avds ]; then
    if [ "${MOCK_INSTALL:-0}" != 1 ] || [ -f "$MOCK_HOME/created" ]; then
        printf 'OmniCon\n'
    fi
    printf 'OtherAVD\n'
    exit 0
fi
[ "$1" = -avd ] && [ "$2" = OmniCon ] || exit 1
printf '%s\n' "$*" >> "$MOCK_HOME/emulator.log"
touch "$MOCK_HOME/online"
sleep 5
