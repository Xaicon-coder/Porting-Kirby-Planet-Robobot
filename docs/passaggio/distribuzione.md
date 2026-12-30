# Area: preparazione, telefoni e pubblicazione

## Obiettivo
Chi ha il proprio dump installa e gioca senza conoscenze tecniche, da GitHub o da Recomp Launcher, su Windows, Android e iPhone.

## Stato
- **0.1.1 beta** pubblicata il 28 dicembre (PR 28). In `main` ci sono già novità non pubblicate: PR 26, 27, 32, 33 e 34.
- **Windows:** preparazione guidata provata con Kirby su un solo PC, circa 80-97 secondi. Non provati PC lenti e PC senza MSYS2.
- **Formati:** provati `.3ds` e `.cia` decifrati. Non provati un `.cia` creato direttamente da una console e i file cifrati.
- **Recomp Launcher:** PlanetPort è nel [catalogo](https://recomplauncher.com/game/porting-kirby-planet-robobot). Il
  proprietario ha avviato la 0.1.1 da lì; la configurazione facile completa nel programma vero non risulta provata.
- **Android e iPhone:** le app si avviano su emulatore e simulatore con il nostro programma. Kirby si compila per ARM64, ma non
  è mai stato avviato su un telefono.
- **Chiave Android:** nella compilazione della 0.1.1 i secrets `ANDROID_KEYSTORE_B64`, `ANDROID_KEYSTORE_PASS` e
  `ANDROID_KEY_ALIAS` erano vuoti. Senza, per aggiornare l'app bisogna disinstallarla e si perdono i salvataggi.

## File coinvolti
`planetport/prepara/`, `planetport/pacchetto.py`, `planetport/prova_preparazione.py`, `planetport/telefono/`,
`planetport/prova_android.sh`, `planetport/prova_iphone.sh`, `planetport/VERSION`, `engine/runtime/setup.cpp`, `gioco.cpp` e
`modulo.h`, `engine/android/`, `.github/workflows/`, `recomplauncher.json`, `docs/release/`, `README.md`, `README.it.md`.

## Prossimo passo
Preparare la 0.2 quando le altre aree hanno finito: note in `docs/release/0.2.0.md`, prima in inglese e poi in italiano, e
`planetport/VERSION`. Procedura in [PROGETTO.md](../PROGETTO.md#pubblicare-una-versione). Nel frattempo si può provare Kirby su
un telefono vero, con l'aiuto del proprietario.

## Finito quando
Proposta, da confermare: 0.2 pubblicata, con tutti i controlli verdi e una prova con Kirby del pacchetto finale; configurazione
facile completata nel vero Recomp Launcher; Kirby avviato almeno su un telefono Android e un iPhone, oppure limite scritto nelle note.

## Decisioni già prese
- Contenuto della 0.2: menu F1, comandi, obiettivi, stile grafico, correzioni di lentezza e memoria, texture HD, schermo unico, 3D, schermi larghi 16:9 e 21:9, livelli grafici da molto bassa a ultra con scelta automatica, cartella delle mod e texture personalizzate, motore grafico nuovo se la prova convince, shader preparati al primo avvio e meno ritardo dei comandi. Resta una versione unica, anche se esce più tardi (deciso il 30 dicembre).
- Prima della 0.2 esce una 0.1.2 piccola con le correzioni di lentezza, memoria e schermi invertiti; si compila da `main` (menu F1, comandi, obiettivi, AI), con i difetti dell'AI nelle note. Tappe successive: 0.2.5 versioni per Linux e Mac; 0.3 prove complete e telefoni; 0.4 versione leggera per dispositivi vecchi; 0.5 passaggio dei
  salvataggi e cronometro; 0.6 FSR, NIS e DLSS; 1.0 rifiniture e guide. Il motore grafico nuovo è anticipato a subito dopo la 0.1.2 (30 dicembre), partendo da una prova sul livello 1-1; schermi larghi, 3D e mod slittano.
- Una versione si pubblica solo con il sì del proprietario, dalla bozza creata da `release.yml`. Mai come pre-release: il
  launcher e Recomp Launcher le saltano. "beta" sta solo nel titolo.
- Tag `pc-vX.Y.Z`; file `PlanetPort-windows-x64.zip` e `.tar.gz`, `PlanetPort-android.apk`, `PlanetPort-iphone.ipa`.
- Nessun pacchetto contiene il gioco o il codice tradotto. I file preparati per i telefoni restano di chi li ha creati.
- Recomp Launcher: `recomplauncher.json` in ogni zip, aggiornamenti spenti, dati solo in `{data}`. Il sito si aggiorna dopo una
  nuova versione, anche con ore di ritardo. Sulla pagina resta lo sfondo ufficiale con Kirby, non il nostro.
- Con la 0.2: provare gli obiettivi nel vero Recomp Launcher, consegnare `planetport/obiettivi/recomp-achievements.json` e
  cambiare nella scheda la risposta "It's planned".
- La vecchia app basata su Azahar è abbandonata: resta solo nella cronologia, fino al commit `cba66f3`.
