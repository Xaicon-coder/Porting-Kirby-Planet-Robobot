#!/usr/bin/env bash
# PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
#
# Builds PlanetPort for Windows (x64) and leaves the ready-to-zip folder in the given directory.
# Run it from Git Bash inside a Visual Studio x64 developer prompt, with CMake, Ninja and Python.
# Qt is downloaded by azahar's CMake.
#
#   bash scripts/build_windows.sh output-directory

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUTPUT="${1:?usage: build_windows.sh output-directory}"
export AZAHAR_DIR="${AZAHAR_DIR:-$ROOT/third_party/azahar-ports}"
BUILD_DIR="$AZAHAR_DIR/build"
VERSION="$(tr -d '[:space:]' <"$ROOT/ports/windows/VERSION")"
[[ -n "$VERSION" ]] || { echo "error: ports/windows/VERSION is empty" >&2; exit 1; }
command -v cl >/dev/null 2>&1 || { echo "error: MSVC not found (use a developer prompt)" >&2; exit 1; }

bash "$ROOT/scripts/fetch_azahar.sh"
python "$ROOT/scripts/patch_azahar_ports.py" "$AZAHAR_DIR"

LAUNCHER=()
if command -v ccache >/dev/null 2>&1; then
    LAUNCHER=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

echo "==> Configuring PlanetPort $VERSION for Windows"
cmake -S "$AZAHAR_DIR" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=cl \
    -DCMAKE_CXX_COMPILER=cl \
    ${LAUNCHER[@]+"${LAUNCHER[@]}"} \
    -DGIT_TAG="$VERSION" \
    -DENABLE_QT=ON \
    -DENABLE_FFMPEG=OFF \
    -DENABLE_BUILTIN_KEYBLOB=OFF \
    -DENABLE_WEB_SERVICE=OFF \
    -DENABLE_SCRIPTING=OFF \
    -DENABLE_GDBSTUB=OFF \
    -DENABLE_LIBUSB=OFF \
    -DENABLE_DISCORD_RPC=OFF \
    -DENABLE_ROOM_STANDALONE=OFF \
    -DENABLE_TESTS=OFF \
    -DCITRA_WARNINGS_AS_ERRORS=OFF

echo "==> Building"
cmake --build "$BUILD_DIR"
cmake --build "$BUILD_DIR" --target bundle

echo "==> Testing profiles, benchmark and updater"
cmake --build "$BUILD_DIR" --target planetport_tests
QT_BIN="$(sed -n 's/^Qt6_DIR:[A-Z]*=//p' "$BUILD_DIR/CMakeCache.txt")/../../../bin"
TESTS="$(find "$BUILD_DIR" -name planetport_tests.exe | head -n 1)"
# The report goes through a file: on Windows, Qt does not always print it.
REPORT="$BUILD_DIR/planetport_tests.txt"
rm -f "$REPORT"
RESULT=0
PATH="$(cd "$QT_BIN" && pwd):$PATH" "$TESTS" -o "$REPORT,txt" || RESULT=$?
cat "$REPORT"
[[ $RESULT -eq 0 ]] && grep -q "^Totals: .* 0 failed" "$REPORT" \
    || { echo "error: the tests failed" >&2; exit 1; }

rm -rf "$OUTPUT"
mkdir -p "$OUTPUT"
cp -R "$BUILD_DIR/bundle/." "$OUTPUT/"
# windeployqt also copies libraries that this program never loads: FFmpeg (its Qt plugin is removed
# by azahar's bundling) and the DirectX 12 shader compiler, whose dxil.dll is not free software.
# icuuc.dll is a copy of the one in Windows, which has it since Windows 10 version 1903.
rm -f "$OUTPUT"/av{codec,format,util}-*.dll "$OUTPUT"/sw{resample,scale}-*.dll \
    "$OUTPUT"/dxcompiler.dll "$OUTPUT"/dxil.dll "$OUTPUT"/icuuc.dll
bash "$ROOT/scripts/port_licenses.sh" windows "$AZAHAR_DIR" "$OUTPUT/licenze"
cp "$ROOT/ports/windows/LEGGIMI.txt" "$OUTPUT/"

[[ -f "$OUTPUT/PlanetPort.exe" ]] || { echo "error: PlanetPort.exe not found" >&2; exit 1; }
[[ -f "$OUTPUT/Qt6Core.dll" && -f "$OUTPUT/plugins/platforms/qwindows.dll" ]] \
    || { echo "error: Qt was not bundled" >&2; exit 1; }
# Without these the program cannot look for updates.
[[ -f "$OUTPUT/Qt6Network.dll" && -f "$OUTPUT/plugins/tls/qschannelbackend.dll" ]] \
    || { echo "error: Qt's HTTPS support was not bundled" >&2; exit 1; }
# LibreSSL is incompatible with the GPL (see THIRD_PARTY_NOTICES.md): it must stay out.
if grep -qa "LibreSSL" "$OUTPUT/PlanetPort.exe"; then echo "error: LibreSSL is linked" >&2; exit 1; fi
if find "$OUTPUT" -iname "libssl*" -o -iname "libcrypto*" | grep .; then
    echo "error: OpenSSL or LibreSSL libraries were bundled" >&2
    exit 1
fi
(cd "$OUTPUT" && find . -type f -exec ls -s {} +)
echo "==> Done: $OUTPUT"
