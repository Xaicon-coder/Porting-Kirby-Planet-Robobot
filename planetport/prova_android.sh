#!/bin/sh
# La prova di planetport/prova.py sull'emulatore Android, con l'app senza gioco e un pacchetto da importare. Usa adb root,
# che i telefoni normali non hanno: i file copiati con adb appartengono alla shell e l'app non li può leggere, quindi
# vanno assegnati all'app.
#   planetport/prova_android.sh <app.apk> <pacchetto di telefono.py> <cartella per le immagini>
set -e
APK=$1 PACCHETTO=$2 FUORI=$3
APP=io.github.xaiconcoder.planetport
CARTELLA=/data/media/0/Android/data/$APP
CASA=$CARTELLA/files
adb root
adb wait-for-device
adb install -r "$APK"
UTENTE=$(adb shell stat -c %u /data/data/$APP | tr -d '\r')
mkdir -p "$FUORI"
cat > "$FUORI/ambiente.txt" <<FINE
SDL_AUDIO_DRIVER=dummy
RECOMP_DETERMINISTIC=1
RECOMP_FRAMES=180
RECOMP_SHOT=60
RECOMP_INPUT=150:A:60
GPU_BACKEND=${GPU_BACKEND:-sw}
FINE
adb shell mkdir -p "$CASA"
adb push "$PACCHETTO" "$CASA/gioco.planetport" >/dev/null
adb push "$FUORI/ambiente.txt" "$CASA/ambiente.txt" >/dev/null
adb shell chown -R "$UTENTE:ext_data_rw" "$CARTELLA"
adb shell restorecon -R "$CARTELLA"
# il primo avvio importa il gioco, il secondo lo apre e basta
for giro in 1 2; do
  adb shell am force-stop $APP
  adb shell rm -f "$CASA/shot_*.ppm"
  adb logcat -c
  adb shell am start -W -n $APP/.ImportaActivity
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
if adb shell "[ -f $CASA/gioco.planetport ]"; then echo "ERRORE: il pacchetto importato non è stato tolto"; exit 1; fi
python3 "$(dirname "$0")/prova.py" --controlla "$FUORI/1" "$FUORI/2"
