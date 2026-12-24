#!/usr/bin/env bash
# PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
#
# Builds the PlanetPort APK (arm64-v8a and x86_64, Android 10 or later). Needs JDK 17 and the
# Android SDK (ANDROID_HOME); Gradle downloads the NDK by itself.
#
#   bash scripts/build_android.sh [output.apk]
#
# Signing: with ANDROID_KEYSTORE_B64, ANDROID_KEY_ALIAS and ANDROID_KEYSTORE_PASS the APK is signed
# with that key, otherwise with the debug key of this machine.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUTPUT="${1:-$ROOT/PlanetPort.apk}"
export AZAHAR_DIR="${AZAHAR_DIR:-$ROOT/third_party/azahar-ports}"
VERSION="$(sed -n 's/^ *MARKETING_VERSION: *"\(.*\)".*/\1/p' "$ROOT/App/project.yml")"
[[ -n "$VERSION" ]] || { echo "error: MARKETING_VERSION not found in App/project.yml" >&2; exit 1; }

bash "$ROOT/scripts/fetch_azahar.sh"
python3 "$ROOT/scripts/patch_azahar_ports.py" "$AZAHAR_DIR"
bash "$ROOT/scripts/port_licenses.sh" android "$AZAHAR_DIR" \
    "$AZAHAR_DIR/src/android/app/src/main/assets/licenses"

if command -v ccache >/dev/null 2>&1; then
    NDK_CCACHE="$(command -v ccache)"
    export NDK_CCACHE
fi
if [[ -n "${ANDROID_KEYSTORE_B64:-}" ]]; then
    ANDROID_KEYSTORE_FILE="$(mktemp)"
    export ANDROID_KEYSTORE_FILE
    trap 'rm -f "$ANDROID_KEYSTORE_FILE"' EXIT
    base64 --decode <<<"$ANDROID_KEYSTORE_B64" >"$ANDROID_KEYSTORE_FILE"
fi

echo "==> Building PlanetPort $VERSION for Android"
export GIT_TAG_NAME="$VERSION"
(cd "$AZAHAR_DIR/src/android" && bash ./gradlew --no-daemon assembleVanillaRelease)

APKS=("$AZAHAR_DIR"/src/android/app/build/outputs/apk/vanilla/release/*.apk)
[[ ${#APKS[@]} -eq 1 && -f "${APKS[0]}" ]] || { echo "error: APK not found" >&2; exit 1; }
cp "${APKS[0]}" "$OUTPUT"

# LibreSSL is incompatible with the GPL (see THIRD_PARTY_NOTICES.md): it must stay out.
WORK="$(mktemp -d)"
unzip -q "$OUTPUT" 'lib/*' 'assets/licenses/*' -d "$WORK"
[[ -f "$WORK/lib/arm64-v8a/libcitra-android.so" ]] || { echo "error: arm64 core missing" >&2; exit 1; }
[[ -f "$WORK/assets/licenses/LICENSE.txt" ]] || { echo "error: license texts missing" >&2; exit 1; }
if grep -rqa "LibreSSL" "$WORK/lib"; then echo "error: LibreSSL is linked" >&2; exit 1; fi
if find "$WORK/lib" -iname "libssl*" -o -iname "libcrypto*" | grep .; then
    echo "error: OpenSSL or LibreSSL libraries were bundled" >&2
    exit 1
fi
ls -sh "$WORK"/lib/* "$WORK/assets/licenses"
rm -rf "$WORK"
ls -lh "$OUTPUT"
echo "==> Done: $OUTPUT"
