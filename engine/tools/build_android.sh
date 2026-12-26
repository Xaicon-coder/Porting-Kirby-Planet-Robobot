#!/bin/sh
# Make the Android app of a recompiled game (generated/<name>, from tools/regen.sh or tools/port.py):
#   tools/build_android.sh <name> [<abi>...]     (default abi: arm64-v8a; x86_64 for the emulator)
#   tools/build_android.sh --senza-gioco [<abi>...]
#     the app as it is given to players: no game's code either (planetport/telefono/telefono.py makes the file with the
#     game that it imports). The only one that can be shared.
# Needs the Android SDK (ANDROID_HOME), the NDK (ANDROID_NDK_HOME, r27 or later), cmake, ninja, gradle and Java 17.
# The libraries are downloaded and built once per abi into external/android/<abi>.
# The app holds the game's recompiled code: it comes from your own dump, do not share it. It holds none of the game's
# files: those go into Android/data/io.github.xaiconcoder.planetport/files/game/ (exheader.bin, code.bin, info.json,
# romfs.bin from data/<name>).
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
N=$1
SENZA=false
if [ "$N" = --senza-gioco ]; then
  SENZA=true N=PlanetPort
  GIOCO="-DSENZA_GIOCO=ON"
else
  GIOCO="-DGAME=$N"
fi
$SENZA || [ -f "generated/$N/table.c" ] || { echo "usage: $0 <name> [<abi>...] (generated/<name> missing)"; exit 1; }
shift
[ $# -gt 0 ] || set -- arm64-v8a
NDK=${ANDROID_NDK_HOME:?the NDK folder}
: "${ANDROID_HOME:?the Android SDK folder}"
API=33
SRC=$ROOT/external/android/src
mkdir -p "$SRC"
get() {  # <folder> <tag> <url>
  [ -d "$SRC/$1" ] || git clone -q --depth 1 -b "$2" "$3" "$SRC/$1"
}
get sdl release-3.4.x https://github.com/libsdl-org/SDL.git
get freetype VER-2-13-3 https://github.com/freetype/freetype.git
get harfbuzz 10.4.0 https://github.com/harfbuzz/harfbuzz.git
get vulkan-headers v1.4.309 https://github.com/KhronosGroup/Vulkan-Headers.git

rm -rf "build-android/libs"
for ABI in "$@"; do
  P=$ROOT/external/android/$ABI
  B=$ROOT/external/android/build/$ABI
  T="-G Ninja -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake -DANDROID_ABI=$ABI
     -DANDROID_PLATFORM=android-$API -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Release"
  dep() {  # <folder> <cmake options...>
    d=$1; shift
    cmake -S "$SRC/$d" -B "$B/$d" $T -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_INSTALL_PREFIX="$P" "$@" >/dev/null
    cmake --build "$B/$d" >/dev/null
    cmake --install "$B/$d" >/dev/null
  }
  if [ ! -f "$P/pronto" ]; then
    dep sdl -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384
    dep freetype -DBUILD_SHARED_LIBS=OFF -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_PNG=ON -DFT_DISABLE_BZIP2=ON
    dep harfbuzz -DBUILD_SHARED_LIBS=OFF -DHB_HAVE_FREETYPE=ON -DHB_BUILD_SUBSET=OFF \
      -DCMAKE_FIND_ROOT_PATH="$P" -DCMAKE_PREFIX_PATH="$P"
    cp -r "$SRC/vulkan-headers/include/." "$P/include/"
    # shaderc: its source comes with the NDK
    "$NDK/ndk-build" -C "$NDK/sources/third_party/shaderc" NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=Android.mk \
      APP_STL=c++_static APP_ABI="$ABI" APP_PLATFORM=android-$API NDK_OUT="$B/shaderc" NDK_LIBS_OUT="$B/shaderc-libs" \
      NDK_APP_LIBS_OUT="$B/shaderc-libs" -j4 libshaderc_combined >"$B/shaderc.log" 2>&1 || { tail -40 "$B/shaderc.log"; exit 1; }
    cp "$(find "$B/shaderc" "$NDK/sources/third_party/shaderc/libs" -name 'libshaderc*.a' -path "*$ABI*" 2>/dev/null |
          xargs ls -S | head -1)" "$P/lib/libshaderc.a"
    cp -r "$(dirname "$(find "$NDK/sources/third_party/shaderc" -path '*shaderc/shaderc.h' | head -1)")" "$P/include/"
    touch "$P/pronto"
  fi
  cmake -S . -B "build-android/$N-$ABI" $T $GIOCO -DSDL3_DIR="$P/lib/cmake/SDL3" >/dev/null
  cmake --build "build-android/$N-$ABI"
  mkdir -p "build-android/libs/$ABI"
  cp "build-android/$N-$ABI/libmain.so" "$P/lib/libSDL3.so" "build-android/libs/$ABI/"
  # (gradle strips them only with the exact NDK version it expects)
  "$(find "$NDK/toolchains/llvm/prebuilt" -name llvm-strip | head -1)" --strip-unneeded "build-android/libs/$ABI/"*.so
done
# (the licences of what the app holds, in its assets)
L=$ROOT/build-android/risorse/licenze
rm -rf "$L"
mkdir -p "$L"
cp ../LICENSE "$L/PlanetPort-EUPL-1.2.txt"
cp ../THIRD_PARTY_NOTICES.md "$L/"
cp "$SRC/sdl/LICENSE.txt" "$L/SDL3.txt"
cp "$SRC/freetype/docs/FTL.TXT" "$L/FreeType.txt"
cp "$SRC/harfbuzz/COPYING" "$L/HarfBuzz.txt"
# (the NDK's copy of shaderc lacks its own licence, but has those of glslang and SPIRV-Tools)
[ -f "$SRC/shaderc-LICENSE" ] ||
  curl -sSfL -o "$SRC/shaderc-LICENSE" https://raw.githubusercontent.com/google/shaderc/v2024.4/LICENSE
cp "$SRC/shaderc-LICENSE" "$L/shaderc.txt"
find "$NDK/sources/third_party/shaderc" -name 'LICENSE*' -type f | while read -r f; do
  cp "$f" "$L/shaderc-$(basename "$(dirname "$f")").txt"
done
gradle -q -p android assembleRelease "-Psdl=$SRC/sdl" "-Plibs=$ROOT/build-android/libs" "-Prisorse=$ROOT/build-android/risorse" "-PsenzaGioco=$SENZA"
cp android/app/build/outputs/apk/release/app-release.apk "build-android/$N.apk"
echo "built build-android/$N.apk ($(du -h "build-android/$N.apk" | cut -f1))"
