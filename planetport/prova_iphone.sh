#!/bin/sh
# La prova di planetport/prova.py sul simulatore iPhone (su Mac), con l'app a cui telefono.py ha aggiunto il programma.
#   planetport/prova_iphone.sh <app.ipa> <cartella nuova per le immagini>
set -e
IPA=$1 FUORI=$2
APP=io.github.xaiconcoder.planetport
mkdir -p "$FUORI"
unzip -q "$IPA" -d "$FUORI/app"
# il simulatore accetta una firma senza certificato; su un telefono firma lo strumento con cui si installa l'app
codesign --force --sign - "$FUORI/app/Payload/PlanetPort.app/Frameworks/gioco.dylib"
codesign --force --sign - "$FUORI/app/Payload/PlanetPort.app"
TELEFONO=$(xcrun simctl list devices available | sed -n 's/^ *iPhone.*(\([0-9A-F-]\{36\}\)).*/\1/p' | head -1)
[ -n "$TELEFONO" ] || { echo "nessun simulatore iPhone"; exit 1; }
xcrun simctl boot "$TELEFONO" || true
xcrun simctl bootstatus "$TELEFONO" -b >/dev/null
trap 'xcrun simctl shutdown "$TELEFONO"' EXIT
xcrun simctl install "$TELEFONO" "$FUORI/app/Payload/PlanetPort.app"
CASA=$(xcrun simctl get_app_container "$TELEFONO" $APP data)
for giro in 1 2; do
  xcrun simctl terminate "$TELEFONO" $APP 2>/dev/null || true
  rm -f "$CASA"/tmp/shot_*.ppm
  mkdir -p "$FUORI/$giro"
  SIMCTL_CHILD_SDL_AUDIO_DRIVER=dummy SIMCTL_CHILD_RECOMP_DETERMINISTIC=1 SIMCTL_CHILD_RECOMP_FRAMES=180 \
    SIMCTL_CHILD_RECOMP_SHOT=60 SIMCTL_CHILD_RECOMP_INPUT=150:A:60 SIMCTL_CHILD_GPU_BACKEND="${GPU_BACKEND:-sw}" \
    xcrun simctl launch --stdout="$(cd "$FUORI/$giro" && pwd)/uscita.txt" --stderr="$(cd "$FUORI/$giro" && pwd)/errori.txt" "$TELEFONO" $APP
  i=0
  while [ $i -lt 90 ] && ! [ -f "$CASA/tmp/shot_top_000180.ppm" ]; do sleep 1; i=$((i + 1)); done
  sleep 2
  if ! cp "$CASA"/tmp/shot_top_000060.ppm "$CASA"/tmp/shot_top_000120.ppm "$CASA"/tmp/shot_top_000180.ppm "$FUORI/$giro/"; then
    tail -40 "$FUORI/$giro/uscita.txt" "$FUORI/$giro/errori.txt"
    xcrun simctl io "$TELEFONO" screenshot "$FUORI/$giro/schermo.png" || true
    ls -t ~/Library/Logs/DiagnosticReports 2>/dev/null | head -3
    exit 1
  fi
done
python3 "$(dirname "$0")/prova.py" --controlla "$FUORI/1" "$FUORI/2"
