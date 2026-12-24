# PlanetPort

<img src="docs/images/icona.svg" alt="Icona di PlanetPort: un pianeta rosa con un anello azzurro e il simbolo play" width="128">

App per iPhone e iPad basata sul core dell'emulatore open source
[Azahar](https://github.com/azahar-emu/azahar), con un'interfaccia in italiano pensata per giocare
al **tuo** dump di *Kirby: Planet Robobot*.

> **Stato: la build riesce, l'app non è ancora stata provata su un dispositivo.** Non abbiamo
> ancora conferme su avvio, velocità, audio, controlli e multiplayer. I dettagli sono in
> [Cosa è stato verificato](#cosa-è-stato-verificato).

PlanetPort non contiene la ROM, chiavi, firmware o grafica Nintendo. Il gioco lo aggiungi tu
dall'app, dopo averlo estratto dalla tua console e dalla tua cartuccia.

Ci sono anche build di prova per **Android** e **Windows**, con lo stesso core ma con l'interfaccia di
Azahar: vedi [PlanetPort per Android e Windows](docs/ANDROID_WINDOWS.md). Il resto di questa pagina
riguarda l'app per iPhone e iPad.

## Come funziona

Nonostante il nome del repository, **PlanetPort non è un porting nativo del gioco**. Il sorgente di
Planet Robobot non è pubblico, quindi il gioco non è stato riscritto né ricompilato per iOS:
PlanetPort emula un Nintendo 3DS ed esegue il gioco originale dal tuo dump. Non è nemmeno l'unico
modo di farlo su iPhone, perché esistono altri emulatori 3DS per iOS, come Folium e Manic EMU.

Di specifico PlanetPort ha l'interfaccia, costruita intorno a un solo gioco. Può aprire anche altri
giochi 3DS, ma la compatibilità dipende da Azahar. È composto da:

- **Interfaccia nativa iOS** in SwiftUI e UIKit: libreria giochi, controlli touch multitocco,
  controller Bluetooth, giroscopio, salvataggi rapidi, menu di pausa.
- **Core di emulazione Azahar** (il successore open source di Citra), integrato come framework
  nativo `PlanetCore`. Il codice ARM del gioco viene eseguito dal JIT Dynarmic quando iOS lo
  permette, altrimenti dall'interprete veloce di Azahar.
- **Grafica Vulkan su Metal** tramite MoltenVK, con risoluzione interna fino a 6x.
- **Multiplayer** tramite le stanze di rete di Azahar, che emulano il wireless locale del 3DS.
  È quello che usa la modalità Team Kirby Clash di Planet Robobot.

I dettagli tecnici sono in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Cosa ti serve

- Un **iPhone o iPad** con iOS 17 o successivo (da iPhone XS/XR in poi). Le build per il
  simulatore non sono supportate.
- Un **Apple ID**. Quello gratuito basta, ma l'app va reinstallata ogni 7 giorni.
- Una **console 3DS** con la tua copia di Kirby: Planet Robobot, per fare il dump.

Per installare l'IPA già pronto basta un computer, anche Windows: vai a
[Installare senza Mac](#installare-senza-mac-da-windows). Per compilare l'app da te servono invece un
**Mac** con Xcode 16 o successivo e [Homebrew](https://brew.sh), con questi strumenti:

```bash
brew install cmake ninja xcodegen git python
```

## Compilare l'app

Dalla cartella del progetto lancia:

```bash
bash scripts/bootstrap.sh
```

Lo script esegue quattro passi:

1. Scarica Azahar al commit verificato (`12bde376`) con tutti i sottomoduli, in `third_party/azahar`.
2. Applica le patch per iOS con `scripts/patch_azahar.py`. Se una patch non trova il punto
   esatto, lo script si ferma.
3. Compila il core e il bridge per `iphoneos arm64` e produce `build/PlanetCore.framework`.
   La prima compilazione richiede da 20 a 40 minuti.
4. Genera il progetto Xcode `App/PlanetPort.xcodeproj` con XcodeGen.

Poi in Xcode:

1. Apri `App/PlanetPort.xcodeproj`.
2. Seleziona il target **PlanetPort**, scheda *Signing & Capabilities*, e scegli il tuo **Team**.
   Se Xcode segnala il bundle id come già usato, cambia `org.planetport.app` con un valore tuo.
3. Collega l'iPhone, selezionalo come destinazione e premi **Run**.

Se modifichi solo il codice Swift non serve ricompilare il core. Dopo una modifica al bridge
Objective-C++ ricompila il framework con:

```bash
bash scripts/build_core.sh --no-fetch
```

Se cambi il commit di Azahar in `scripts/fetch_azahar.sh`, aggiungi `--force` per ripartire da
un sorgente pulito.

## Installare senza Mac (da Windows)

Non serve avere un Mac. GitHub compila l'app su un Mac virtuale a ogni modifica del repository,
gratis per i repository pubblici. La compilazione del 25 ottobre 2026 è durata circa 20
minuti.

Anche le pull request verso `main` vengono compilate, ma senza aggiornare le release: il loro IPA
si scarica dagli *Artifacts* dell'esecuzione nella scheda **Actions**.

1. Apri [Releases](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases) e scarica
   il file `.ipa` dalla versione numerata più recente. Se non ce n'è ancora una, o se vuoi la build
   più aggiornata, usa la release di prova *latest*, che viene sostituita a ogni modifica.
2. Sul PC installa iTunes e iCloud scaricati dal sito Apple, non quelli del Microsoft Store, e
   poi [Sideloadly](https://sideloadly.io).
3. Sull'iPhone attiva *Impostazioni > Privacy e sicurezza > Modalità sviluppatore* e riavvia.
4. Collega l'iPhone via USB, trascina il file `.ipa` in Sideloadly, inserisci il tuo Apple ID
   e premi **Start**. Con un Apple ID gratuito l'app va reinstallata ogni 7 giorni; Sideloadly
   può rinnovarla da solo quando l'iPhone è collegato.
5. Al primo avvio iOS chiede di fidarsi dello sviluppatore: *Impostazioni > Generali > VPN e
   gestione dispositivi*.

Se una compilazione fallisce, la scheda **Actions** mostra l'errore e l'artifact *build-logs*
contiene i log completi.

## Preparare il gioco

Azahar avvia solo giochi **decriptati**. Il dump si fa con GodMode9 sulla tua 3DS con firmware
modificato:

1. Inserisci la cartuccia di Planet Robobot e avvia GodMode9.
2. Apri `[C:] GAMECART`, premi A sul file `.trim.3ds` e scegli **NCSD image options** e poi
   **Decrypt file (…)**. In alternativa scegli **Build CIA from file**.
3. Il file decriptato finisce in `/gm9/out/` sulla scheda SD. Copialo sul Mac o su iCloud Drive.

Gli aggiornamenti e i DLC si installano come `.cia` decriptati, sempre dall'app.

Per importare il gioco hai due strade:

- **Dall'app.** Tocca **Importa** e scegli il file `.3ds`, `.cci`, `.cxi` o `.cia`. I `.cia`
  vengono installati nella scheda SD emulata.
- **Dall'app File.** Apri *Sul mio iPhone*, poi *PlanetPort*, di nuovo *PlanetPort* e infine
  *games*, e trascina lì il file. L'app lo trova al successivo aggiornamento della lista, che si
  fa tirando giù l'elenco dei giochi.

## JIT e velocità

Per emulare il 3DS più in fretta serve il JIT, cioè la possibilità di generare codice eseguibile.
iOS la concede solo se all'app è collegato un debugger. Senza JIT PlanetPort usa l'interprete di
Azahar, che non richiede attivazioni ma è molto più lento: il gioco può restare sotto la velocità
piena. Non abbiamo ancora misure su dispositivi reali.

Per provare ad attivare il JIT:

1. Installa l'app con Sideloadly, SideStore oppure Xcode.
2. Avviala da Xcode con il debugger collegato, oppure tramite
   [StikDebug](https://github.com/StephenDev0/StikDebug), che richiede iOS 17.4 o successivo e un
   file di pairing.
3. Nella schermata principale compare l'indicatore verde **JIT attivo**.

Su **iOS 26** le app devono essere adattate apposta per il JIT e PlanetPort non lo è ancora: metti
in conto di usare l'interprete. L'app controlla all'avvio se il JIT è utilizzabile e, se non lo è,
passa da sola all'interprete.

## Multiplayer

La modalità Team Kirby Clash usa il wireless locale del 3DS. PlanetPort lo emula con le stanze di
Azahar. Ogni giocatore deve avere **la propria copia** del gioco nella propria app.

**Sulla stessa rete Wi-Fi:**

1. Un giocatore apre **Multiplayer** e tocca **Ospita una stanza**, con 4 giocatori.
2. Gli altri vedono la stanza in **Stanze nella tua rete Wi-Fi** e la toccano per entrare.
3. Tutti avviano il gioco e scelgono la modalità multigiocatore locale di Team Kirby Clash.

Il primo collegamento fa comparire la richiesta di accesso alla rete locale di iOS: va
accettata.

**Via Internet** ci sono due opzioni:

- **Port forwarding.** Chi ospita apre la porta **UDP 24872** sul router e comunica il proprio
  IP pubblico. Gli altri usano **Connettiti a un indirizzo**.
- **VPN mesh.** Più semplice e senza toccare il router: tutti installano Tailscale o ZeroTier e
  usano l'indirizzo VPN di chi ospita.

**Errori comuni:**

| Messaggio | Soluzione |
|---|---|
| Nome già in uso | Cambia il nome giocatore in *Multiplayer* (da 4 a 10 caratteri) |
| ID console duplicato | *Impostazioni*, sezione *Console*, poi **Rigenera ID console** |
| Indirizzo MAC duplicato | *Impostazioni*, sezione *Console*, poi **Rigenera indirizzo MAC** |
| Impossibile connettersi | Controlla IP e porta, la stessa rete Wi-Fi o il port forwarding |

L'app va tenuta in primo piano: iOS sospende la rete delle app in background. I salvataggi
rapidi non si possono caricare mentre sei in una stanza: è un limite di Azahar.

## Controlli

| 3DS | Touch | Controller |
|---|---|---|
| Circle Pad | levetta a sinistra | levetta sinistra |
| Croce direzionale | opzionale, al posto della levetta | croce |
| A B X Y | rombo a destra | tasti frontali, per posizione o per etichetta |
| L / R | angoli in alto | dorsali |
| ZL / ZR | piccoli, accanto a L/R | grilletti |
| START / SELECT | in basso al centro | Menu / Opzioni |
| Schermo inferiore | tocca direttamente lo schermo | — |
| Giroscopio | movimento dell'iPhone | — |

Con un controller collegato i comandi touch si nascondono. Puoi cambiare questo comportamento
nelle impostazioni.

## Cosa è stato verificato

| Cosa | Stato |
|---|---|
| Compilazione di core e app per iPhone e iPad (arm64) | Riuscita su GitHub Actions, la prima volta il 25 ottobre 2026 con Xcode 16.4 |
| Creazione di un IPA non firmato, per iOS 17 o successivo | Riuscita |
| Installazione e avvio su un dispositivo | **Non provati** |
| Avvio di Planet Robobot, grafica e audio | **Non provati** |
| Velocità, con e senza JIT | **Non misurata** |
| Controlli touch, controller Bluetooth e giroscopio | **Non provati** |
| Salvataggi del gioco e salvataggi rapidi | **Non provati** |
| Multiplayer in Wi-Fi e via Internet | **Non provato** |

Le istruzioni di questa pagina descrivono ciò che l'app è progettata per fare. I punti tecnici più
delicati sono MoltenVK collegato staticamente, le patch al core e la conversione degli assi del
giroscopio.

Se la provi, apri una [segnalazione](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/issues)
con modello di iPhone o iPad, versione di iOS, versione di PlanetPort, JIT attivo o no e cosa è
successo. Non allegare mai il gioco.

## Pubblicare una versione

Questa sezione serve a chi mantiene il progetto. Ogni modifica su `main` aggiorna la release di
prova *latest*. Le versioni numerate, invece, restano tutte disponibili e si preparano così:

1. Imposta `MARKETING_VERSION` in `App/project.yml`, per esempio `"1.1"`.
2. Scrivi le note in `docs/releases/v1.1.md` e unisci tutto in `main`.
3. In **Actions > Build iOS IPA > Run workflow** scegli `main` e scrivi `1.1` nel campo della
   versione.
4. A build finita, in **Releases** trovi la bozza `v1.1` con l'IPA. La vedi solo tu finché non premi
   **Publish release**.

Il workflow si ferma se la versione non coincide con quella dell'app, se mancano le note o se quella
versione è già stata pubblicata.

## Struttura

```
PlanetPort/
  scripts/            bootstrap, download, patch e compilazione del core
  core-bridge/        framework PlanetCore (Objective-C++), API pubblica in include/PlanetCore
  App/                app SwiftUI (project.yml per XcodeGen)
  ports/              icone, note e funzioni aggiunte delle build Android e Windows
  docs/               architettura e contratto delle API Swift
```

## Licenza e marchi

L'app compilata è software libero sotto **GPLv3** ([LICENSE](LICENSE)), perché include parti di
Azahar sotto GPLv3 o successiva. I sorgenti propri di PlanetPort restano sotto **GPLv2 o successiva**.

L'elenco completo dei componenti, con licenze e testi, è in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) e nell'app, in *Info > Licenze di terze parti*. I
principali sono:

- Azahar e Citra (GPLv3 o successiva e GPLv2 o successiva)
- MoltenVK (Apache 2.0)
- Dynarmic (0BSD) e oaknut (MIT)
- OpenAL Soft (LGPLv2 o successiva)

Kirby, Nintendo 3DS e i relativi marchi appartengono a Nintendo. PlanetPort non è affiliato a
Nintendo né ad HAL Laboratory. Usa solo giochi che possiedi e di cui hai fatto il dump tu.
