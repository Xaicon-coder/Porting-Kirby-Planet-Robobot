#!/bin/sh
# L'app iPhone e iPad senza gioco, non firmata (su Mac). telefono.py ci aggiunge il gioco sul computer di chi gioca, che
# poi la firma e la installa.
#   planetport/telefono/ipa.sh <eseguibile compilato per iOS> <uscita.ipa | uscita.app>
# Con un'uscita .app (simulatore) crea solo la cartella dell'app.
set -e
ESEGUIBILE=$1 USCITA=$2
[ -f "$ESEGUIBILE" ] && [ -n "$USCITA" ] || { echo "uso: $0 <eseguibile> <uscita.ipa | uscita.app>"; exit 1; }
RADICE=$(cd "$(dirname "$0")/../.." && pwd)
VERSIONE=$(head -n 1 "$RADICE/planetport/VERSION" | tr -d '\r')
PIATTAFORMA=iPhoneOS
xcrun vtool -show-build "$ESEGUIBILE" | grep -q SIMULATOR && PIATTAFORMA=iPhoneSimulator
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
APP=$T/Payload/PlanetPort.app
mkdir -p "$APP/Frameworks" "$APP/licenze"
cp "$ESEGUIBILE" "$APP/PlanetPort"
strip -S -x "$APP/PlanetPort"  # (i simboli esportati, che servono alla libreria del gioco, restano)
cp "$RADICE/LICENSE" "$APP/licenze/PlanetPort-EUPL-1.2.txt"
cp "$RADICE/THIRD_PARTY_NOTICES.md" "$APP/licenze/"
cp "$RADICE/engine/external/sdl-ios/iphoneos/share/licenses/SDL3/LICENSE.txt" "$APP/licenze/SDL3.txt"
for d in "60x60@2x 120" "60x60@3x 180" "76x76@2x~ipad 152" "83.5x83.5@2x~ipad 167"; do
  set -- $d
  sips -z "$2" "$2" "$RADICE/branding/ios/AppIcon.png" --out "$APP/AppIcon$1.png" >/dev/null
done
ORIENTAMENTI='<string>UIInterfaceOrientationPortrait</string><string>UIInterfaceOrientationLandscapeLeft</string><string>UIInterfaceOrientationLandscapeRight</string>'
cat > "$APP/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>PlanetPort</string>
  <key>CFBundleIdentifier</key><string>io.github.xaiconcoder.planetport</string>
  <key>CFBundleName</key><string>PlanetPort</string>
  <key>CFBundleDisplayName</key><string>PlanetPort</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$VERSIONE</string>
  <key>CFBundleVersion</key><string>${GITHUB_RUN_NUMBER:-1}</string>
  <key>CFBundleSupportedPlatforms</key><array><string>$PIATTAFORMA</string></array>
  <key>MinimumOSVersion</key><string>16.0</string>
  <key>LSRequiresIPhoneOS</key><true/>
  <key>PlanetPortSenzaGioco</key><true/>
  <key>UIDeviceFamily</key><array><integer>1</integer><integer>2</integer></array>
  <key>UILaunchScreen</key><dict/>
  <key>UIRequiresFullScreen</key><true/>
  <key>UIStatusBarHidden</key><true/>
  <key>UIApplicationSupportsIndirectInputEvents</key><true/>
  <key>UISupportedInterfaceOrientations</key><array>$ORIENTAMENTI</array>
  <key>UISupportedInterfaceOrientations~ipad</key><array>$ORIENTAMENTI<string>UIInterfaceOrientationPortraitUpsideDown</string></array>
  <key>GCSupportsControllerUserInteraction</key><true/>
  <key>GCSupportedGameControllers</key><array><dict><key>ProfileName</key><string>ExtendedGamepad</string></dict></array>
  <key>CFBundleIcons</key><dict><key>CFBundlePrimaryIcon</key><dict><key>CFBundleIconFiles</key><array><string>AppIcon60x60</string></array></dict></dict>
  <key>CFBundleIcons~ipad</key><dict><key>CFBundlePrimaryIcon</key><dict><key>CFBundleIconFiles</key><array><string>AppIcon60x60</string><string>AppIcon76x76</string><string>AppIcon83.5x83.5</string></array></dict></dict>
</dict></plist>
PLIST
plutil -lint -s "$APP/Info.plist"
printf 'APPL????' > "$APP/PkgInfo"
case "$USCITA" in
  *.app) rm -rf "$USCITA"; cp -R "$APP" "$USCITA" ;;
  *) rm -f "$USCITA"; U=$(cd "$(dirname "$USCITA")" && pwd)/$(basename "$USCITA"); (cd "$T" && zip -qry "$U" Payload) ;;
esac
echo "creato $USCITA"
