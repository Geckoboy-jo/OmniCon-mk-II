#!/usr/bin/env bash
set -u
[ "$#" -eq 3 ] && [ "$1" = manifest ] && [ "$2" = application-id ] &&
    [ -f "$3" ] || exit 1
if [ -f "$MOCK_HOME/fail-analyzer" ]; then
    printf 'Invalid APK\n' >&2
    exit 1
fi
if [ -f "$MOCK_HOME/invalid-package" ]; then
    printf 'com.example.first;bad\n'
else
    printf 'com.example.first\r\n'
fi
