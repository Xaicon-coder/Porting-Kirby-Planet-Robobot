# PlanetPort per Android e Windows

Le versioni Android e Windows usano lo stesso core dell'app per iPhone, Azahar al commit
`12bde376`, ma un'interfaccia diversa. L'app per iPhone ha un'interfaccia propria in SwiftUI, che
funziona solo su iOS. Qui l'interfaccia è quella di Azahar per Android e per Windows, già tradotta in
italiano, con nome, icona e impostazioni di PlanetPort.

> **Stato: le build si compilano e i programmi si aprono nelle prove automatiche. Il gioco non è
> ancora stato provato** su un telefono o un PC: velocità, grafica, audio, controlli e multiplayer
> sono da verificare.

PlanetPort non contiene la ROM, chiavi o firmware. Serve il tuo dump **decriptato** del gioco: si
prepara come spiegato nel [README](../README.md#preparare-il-gioco).

## Scaricare

- La build più recente di `main` è nella release di prova
  [latest-android-windows](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases/tag/latest-android-windows).
- Le build delle pull request si scaricano dagli *Artifacts* della scheda **Actions**.

## Android

Serve Android 10 o successivo, con processore a 64 bit e OpenGL ES 3.2 o Vulkan.

1. Copia `PlanetPort-android.apk` sul telefono e aprilo. Android chiede di autorizzare
   l'installazione da questa fonte.
2. Al primo avvio scegli una cartella per i dati di PlanetPort e quella con i tuoi giochi.
3. Gli aggiornamenti e i giochi `.cia` si installano dall'app con **Installa CIA**.

L'app si affianca ad Azahar, se lo hai già: usa un identificativo diverso (`org.planetport.app`).

Finché non c'è una chiave di firma del progetto, ogni build è firmata con una chiave diversa. Per
passare a una build nuova devi quindi disinstallare la precedente. I salvataggi restano nella
cartella che hai scelto al primo avvio.

## Windows

Serve Windows 11, oppure Windows 10 dalla versione 1903, a 64 bit, con una scheda grafica che supporti OpenGL 4.3 o Vulkan.

1. Estrai tutto `PlanetPort-windows.zip` e apri `PlanetPort.exe`.
2. Se Windows segnala che manca `VCRUNTIME140.dll` o `MSVCP140.dll`, installa
   [Visual C++ Redistributable x64](https://aka.ms/vs/17/release/vc_redist.x64.exe).
3. Il programma non è firmato, quindi SmartScreen può mostrare un avviso: **Ulteriori informazioni**,
   poi **Esegui comunque**.
4. Scegli la cartella con i tuoi giochi. I `.cia` si installano dal menu **File**.

Dati e salvataggi stanno in `%APPDATA%\PlanetPort`, separati da quelli di Azahar.

## Cosa cambia rispetto ad Azahar

Le modifiche sono in `scripts/patch_azahar_ports.py`:

- nome, icona, identificativo e cartella dei dati di PlanetPort;
- niente chiavi della console incluse, come nell'app per iPhone;
- niente LibreSSL, che ha una licenza incompatibile con la GPL: i giochi non possono fare richieste
  HTTPS;
- niente elenco pubblico delle stanze. Il multiplayer funziona collegandosi all'indirizzo di chi
  ospita;
- niente avvisi per gli aggiornamenti di Azahar;
- su Windows, niente registrazione video, che richiede FFmpeg.

## Compilare

La versione viene da `MARKETING_VERSION` in `App/project.yml`, la stessa dell'app per iPhone.

- **Android**, da Linux o macOS con JDK 17 e Android SDK: `bash scripts/build_android.sh`.
- **Windows**, da Git Bash in un prompt x64 di Visual Studio con CMake, Ninja e Python:
  `bash scripts/build_windows.sh out/PlanetPort`.

Su GitHub le compila il workflow *Build Android and Windows*, che poi apre l'app in un emulatore
Android e il programma su Windows.

### Firma dell'APK

Per avere sempre la stessa firma servono tre *secrets* del repository, in **Settings > Secrets and
variables > Actions**: `ANDROID_KEYSTORE_B64` (il keystore in base64), `ANDROID_KEY_ALIAS` e
`ANDROID_KEYSTORE_PASS`. Conserva una copia del keystore: se lo perdi, chi ha già l'app non potrà più
aggiornarla senza disinstallarla.

## Licenze

Entrambe le build sono distribuite sotto GPLv3. I componenti aggiuntivi sono elencati in
[ports/LICENZE.md](../ports/LICENZE.md). I testi sono nello zip di Windows, nella cartella `licenze`, e
dentro l'APK, in `assets/licenses`.
