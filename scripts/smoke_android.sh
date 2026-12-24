#!/usr/bin/env bash
# PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
#
# Installs the APK on the running Android emulator, opens it and checks that it stays open.
# It does not run a game: speed, graphics and sound need a real phone.
#
#   bash scripts/smoke_android.sh PlanetPort.apk screenshot.png

set -euo pipefail

APK="$1"
SCREENSHOT="$2"
PACKAGE="org.planetport.app"

adb install -r "$APK"
adb logcat -c
adb shell am start -W -n "$PACKAGE/org.citra.citra_emu.ui.main.MainActivity"
sleep 20
adb exec-out screencap -p >"$SCREENSHOT"
adb logcat -d >"${SCREENSHOT%.png}.log"
if grep -A 30 "FATAL EXCEPTION\|Fatal signal" "${SCREENSHOT%.png}.log"; then
    echo "error: the app crashed" >&2
    exit 1
fi
adb shell pidof "$PACKAGE" >/dev/null || { echo "error: the app is not running" >&2; exit 1; }
adb shell dumpsys activity activities | grep -q "ResumedActivity.*$PACKAGE" \
    || { echo "error: the app is not in the foreground" >&2; exit 1; }
echo "==> $PACKAGE opens and stays open"
