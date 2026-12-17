#!/usr/bin/env bash
set -u
[ "${ANDROID_HOME:-}" = "$MOCK_HOME/sdk" ] || exit 1
[ "${ANDROID_SDK_ROOT:-}" = "$MOCK_HOME/sdk" ] || exit 1
case "${0##*/}" in
    sdkmanager)
        printf 'sdkmanager %s\n' "$*" >> "$MOCK_HOME/setup.log"
        [[ "$*" == *"system-images;android-35;google_apis_playstore;x86_64"* ]] || exit 1
        [[ "$*" == *"build-tools;35.0.0"* ]] || exit 1
        ;;
    avdmanager)
        printf 'avdmanager %s\n' "$*" >> "$MOCK_HOME/setup.log"
        [ "$1" = create ] && [ "$2" = avd ] && [ "$3" = -n ] &&
            [ "$4" = OmniCon ] || exit 1
        touch "$MOCK_HOME/created"
        ;;
    *) exit 1 ;;
esac
