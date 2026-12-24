#!/bin/sh
# La prova di planetport/prova.py su un dispositivo Android collegato con adb (nella CI, l'emulatore):
#   planetport/prova_android.sh <app.apk> <cartella dati del programma> <cartella per le immagini>
set -e
APK=$1 DATI=$2 FUORI=$3
APP=io.github.xaiconcoder.planetport
CASA=/sdcard/Android/data/$APP/files
adb install -r "$APK"
mkdir -p "$FUORI"
cat > "$FUORI/ambiente.txt" <<FINE
SDL_AUDIO_DRIVER=dummy
RECOMP_DETERMINISTIC=1
RECOMP_FRAMES=180
RECOMP_SHOT=60
RECOMP_INPUT=150:A:60
GPU_BACKEND=${GPU_BACKEND:-sw}
FINE
for giro in 1 2; do
  adb shell am force-stop $APP
  adb shell rm -rf "$CASA"
  adb shell mkdir -p "$CASA/game"
  for f in exheader.bin code.bin info.json; do adb push "$DATI/$f" "$CASA/game/$f" >/dev/null; done
  adb push "$FUORI/ambiente.txt" "$CASA/ambiente.txt" >/dev/null
  adb logcat -c
  adb shell am start -W -n $APP/.PlanetPortActivity
  i=0
  while [ $i -lt 90 ] && ! adb shell "[ -f $CASA/shot_top_000180.ppm ]"; do sleep 1; i=$((i + 1)); done
  sleep 2
  mkdir -p "$FUORI/$giro"
  adb logcat -d > "$FUORI/$giro/logcat.txt"
  adb pull "$CASA/saves" "$FUORI/$giro/" || true
  cat "$FUORI/$giro"/saves/*/log.txt "$FUORI/$giro/saves/log.txt" 2>/dev/null || true
  for n in 000060 000120 000180; do
    adb pull "$CASA/shot_top_$n.ppm" "$FUORI/$giro/" || { grep -E "SDL|DEBUG|AndroidRuntime|linker" "$FUORI/$giro/logcat.txt" | tail -60; exit 1; }
  done
done
python3 "$(dirname "$0")/prova.py" --controlla "$FUORI/1" "$FUORI/2"
