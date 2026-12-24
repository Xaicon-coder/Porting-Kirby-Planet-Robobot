#!/usr/bin/env bash
# PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
#
# Collects the license texts that ship with the Android and Windows builds. The components shared
# with the iOS app come from licenses/, the others from the azahar checkout that was compiled.
#
#   bash scripts/port_licenses.sh android|windows path/to/azahar output-directory

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PLATFORM="$1"
EXTERNALS="$2/externals"
OUT="$3"

mkdir -p "$OUT"
cp "$ROOT/LICENSE" "$OUT/LICENSE.txt"
cp "$ROOT/ports/LICENZE.md" "$OUT/LICENZE.txt"
for file in "$ROOT"/licenses/*.txt; do
    case "$(basename "$file")" in
        # iOS only, or not part of these builds.
        cereal.txt|libressl.txt) ;;
        *) cp "$file" "$OUT/" ;;
    esac
done

cp "$EXTERNALS/cubeb/LICENSE" "$OUT/cubeb.txt"
cp "$EXTERNALS/inih/inih/LICENSE.txt" "$OUT/inih.txt"
cp "$EXTERNALS/xbyak/COPYRIGHT" "$OUT/xbyak.txt"
cp "$EXTERNALS/dynarmic/externals/zydis/LICENSE" "$OUT/zydis.txt"
cp "$EXTERNALS/dynarmic/externals/zycore/LICENSE" "$OUT/zycore.txt"
cp "$EXTERNALS/spirv-tools/LICENSE" "$OUT/spirv-tools.txt"

case "$PLATFORM" in
    android)
        cp "$EXTERNALS/libadrenotools/LICENSE" "$OUT/libadrenotools.txt"
        cp "$EXTERNALS/libadrenotools/lib/linkernsbypass/LICENSE" "$OUT/linkernsbypass.txt"
        cp "$EXTERNALS/libyuv/LICENSE" "$OUT/libyuv.txt"
        ;;
    windows)
        cp "$EXTERNALS/sdl2/SDL/LICENSE.txt" "$OUT/sdl2.txt"
        cp "$2/dist/qt_themes/qdarkstyle/LICENSE.md" "$OUT/qdarkstyle.txt"
        cp "$2/dist/qt_themes/qdarkstyle_midnight_blue/LICENSE.rst" "$OUT/qdarkstyle-midnight-blue.txt"
        ;;
    *) echo "error: unknown platform '$PLATFORM'" >&2; exit 2 ;;
esac
