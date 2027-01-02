# Progetto tecnico

Obiettivo: *Kirby: Planet Robobot* come programma nativo per Windows, iPhone e Android, partendo dal dump di chi gioca.

## Stato della tecnica

Verificato il 24 dicembre 2026. Quello che segue è dichiarato dai rispettivi progetti e **non è stato provato da noi**.

| Progetto | Che cosa dichiara per Robobot |
|---|---|
| [nathsou/3dsrecomp](https://github.com/nathsou/3dsrecomp) | piena velocità; build per Mac, Linux e iPhone |
| [tsapZ/3dsrecomp](https://github.com/tsapZ/3dsrecomp) | elenca Robobot; aggiunge Windows |
| [ctrnative](https://github.com/zeranemesis/ctrnative) | si avvia nella serie di prove su Windows; Android sperimentale |
| [doopydoop364/3dsrecomp](https://github.com/doopydoop364/3dsrecomp) | completamente giocabile su Linux |
| [Zakuro](https://github.com/fearkov/zakuro) | "Playable", versione europea |

PlanetPort non è quindi la prima ricompilazione. Il suo spazio è un'app dedicata a questo gioco, semplice da
preparare e curata su Windows, iPhone e Android.

## Scelta della base

- **Partire da 3dsrecomp (scelta).** Copre già traduzione, sistema, grafica e audio, con Windows, Mac, Linux e iPhone
  nello stesso codice. In cambio, il codice derivato resta aperto sotto EUPL-1.2 e gli autori vanno citati.
- **Scrivere tutto da zero.** Richiederebbe di rifare CPU, kernel, PICA200 e DSP prima di vedere il gioco.
- **Partire da [3dsrecomp di fearkov](https://github.com/fearkov/3dsrecomp) con Zakuro.** Anche questa è una buona base,
  con licenza MIT, ma le sue build sono per Windows, Linux e Mac: l'iPhone sarebbe tutto da fare.

Le parti nuove stanno in `planetport/`; quelle derivate in `engine/`. La cronologia di git mostra ogni modifica.

## Come funziona

1. `extract.py` legge il dump.
2. `tools/recomp/` traduce il codice ARM11 in C.
3. Il compilatore del dispositivo lo trasforma in codice nativo, insieme a `runtime/`, che sostituisce la console.

Il C generato deriva dal gioco: non entra nel repository, nella CI o nelle release. Per questo un'app pronta non può
contenere il gioco già tradotto, e la traduzione va fatta da chi possiede il dump.

## Preparazione sui tre sistemi

| Sistema | Percorso previsto | Da verificare |
|---|---|---|
| Windows | un programma che riceve il dump, traduce e compila con un compilatore incluso ([come funziona](#preparazione-guidata)) | prova con Robobot su PC più lenti |
| Android | app senza gioco, più la parte tradotta compilata per ARM64 | grafica Vulkan e prestazioni su un telefono vero; la CI prova l'emulatore con la grafica software |
| iPhone | app senza gioco, più la parte tradotta come libreria, preparata sul computer e firmata da chi la installa | firma e memoria riservata su un iPhone vero |

Il gioco per i telefoni lo prepara `planetport/telefono/telefono.py`, dai file estratti sul computer e con lo stesso
compilatore, senza gli SDK di Android e Apple:

    telefono.py android <cartella del gioco> gioco.planetport
    telefono.py iphone  <cartella del gioco> PlanetPort-gioco.ipa --ipa PlanetPort-iphone.ipa

- **Android** (13 o successivo): al primo avvio l'app chiede il file `.planetport` e lo importa.
- **iPhone**: il programma restituisce una copia dell'app con il gioco dentro, da firmare e installare. iOS non carica
  codice aggiunto dopo la firma, quindi il gioco non si può aggiungere sul telefono.

Entrambi i file contengono il gioco e restano di chi li ha preparati.

### Preparazione guidata

Il programma distribuito (`cmake -DSENZA_GIOCO=ON`) non contiene il gioco. Al primo avvio il launcher chiede il dump e:

1. ne estrae i file in `resources/game` (`engine/runtime/setup.cpp`);
2. traduce il codice in C e lo compila in una libreria, `gioco.dll`, con il Python e il clang del pacchetto
   (`planetport/prepara/prepara.py`);
3. si riavvia e la carica (`engine/runtime/gioco.cpp`).

La libreria non dipende da nulla, neppure dalla libreria C: il programma le passa una tabella con ciò che le serve
(`engine/runtime/modulo.h`). Lo stesso formato vale per ogni sistema. `gioco.txt` dice con quale versione degli strumenti
è stata fatta: se un aggiornamento la cambia, o se una partita trova codice mancante, si ripete solo il passo 2.

`planetport/pacchetto.py` mette insieme il pacchetto e si ferma se contiene file di un gioco;
`planetport/prova_preparazione.py` lo prova dal dump al gioco avviato, con il nostro programma al posto di Robobot.

Con Robobot, il 24 dicembre 2026, su un PC con Ryzen 7 7800X3D: circa 97 secondi dal dump al launcher pronto (57 di
traduzione, 38 di compilazione) e 3,9 GB di memoria al massimo, con 16 compilatori insieme. Rifare solo la libreria dopo
un aggiornamento ha richiesto 91 secondi. Su PC più lenti non è stato misurato.

### Pubblicare una versione

1. Aggiornare `planetport/VERSION` e scrivere le note in `docs/release/<versione>.md`.
2. Da GitHub, scheda Actions, avviare **Release** sul ramo `main` con la stessa versione.
3. Il lavoro ripete tutte le prove e crea una bozza `pc-v<versione>` con gli stessi file che le hanno superate. Le 0.x hanno
   "beta" nel titolo, ma non il segno di pre-release: gli aggiornamenti del launcher e Recomp Launcher le saltano.
4. Controllare la bozza e pubblicarla.

## Launcher e grafica su computer

Prima del gioco si apre un launcher (`planetport/launcher`), in italiano o in inglese, da usare con mouse, tastiera o
controller. Si può spegnere, e si riapre con `--launcher` o dal menu in gioco; `--play` lo salta una volta.

- **Aspetto.** Un menu a lista su uno sfondo piatto di stelle e ingranaggi, e pagine dentro un grande ingranaggio blu
  (`scena.cpp`). Forme e SVG (`planetport/launcher/arte`) si tracciano alla grandezza della finestra: restano nitidi e
  pesano poco. "Sfondo animato" spento: il launcher si ridisegna solo quando serve, per i computer vecchi. Una voce nuova
  del menu si aggiunge in `Launcher::fai_menu()`, in `launcher_pc.cpp`.
- **Continua.** Accanto ci sono i due schermi come erano uscendo dal gioco (`last-top.png` e `last-bottom.png`, accanto
  ai salvataggi). L'icona del gioco viene dalla copia di chi gioca. Nessuna immagine del gioco sta nel programma.
- **Comandi di movimento.** Dove il gioco chiede di inclinare il 3DS (`engine/runtime/motion.cpp`): giroscopio di un
  controller PS4, PS5 o Switch, sensore del telefono, oppure levetta destra, tasti T F G H o mouse con il tasto destro.
  I sensori sono accesi solo mentre il gioco li legge.
- **Immagine di sfondo.** Un PNG scelto da chi gioca, o trascinato sulla finestra, prende il posto di stelle e ingranaggi:
  `launcher-background.png`, accanto alle impostazioni e solo su quel computer.
- **Gioca in due.** Compare se il programma ha le librerie di rete; "Unisciti a un amico", nella pagina Launcher e al
  primo avvio, apre PlanetPort Player 2.
- **Salvataggi.** A ogni partita il motore ne fa una copia e tiene le ultime 5. Dal launcher se ne riprende una, di
  entrambe le storie: quello del momento resta tra le copie.

- **Menu durante la partita.** Si apre con F1 o Esc, con il tasto Home del controller o con Select e Start insieme. Grafica,
  schermi e comandi usano le stesse righe del launcher e cambiano subito, tranne poche voci che chiedono un riavvio.
- **Obiettivi.** L'elenco è in `engine/runtime/goals_list.cpp`; `goals_robobot.cpp` li ricava dai progressi che il gioco
  tiene in memoria e nel salvataggio. Quelli raggiunti restano in `achievements.txt`, accanto
  alle impostazioni, uno per tutte e due le storie. Se il gioco parte da RecompLauncher glieli comunica con la libreria
  Recomp Achievements, e l'avviso lo mostra lui. `PlanetPort --achievements` scrive l'elenco nel suo formato
  (`planetport/obiettivi/recomp-achievements.json`).
- **120 fotogrammi al secondo.** Il gioco resta al suo ritmo: tra due sue immagini il motore ne disegna una con ogni
  triangolo a metà strada. Serve Vulkan e uno schermo da almeno 120 Hz.
- **Risoluzione.** Fino a 8 volte quella del 3DS. In automatico disegna al doppio della finestra e poi riduce, e scende
  da sola se la scheda video non ce la fa.
- **Grafica.** Di serie i disegni del gioco restano quelli del 3DS (`texture_graphics=0`). "Upscaling AI" (3, solo Vulkan)
  li rifà 4 volte più grandi sulla scheda video di chi gioca con Real-ESRGAN (`engine/runtime/gpu/vk_texai.cpp`):
  x4plus-anime sulle schede con più di 3 GB di memoria propria, animevideov3 sulle altre. Dove la rete si allontana dal
  disegno del gioco resta il disegno interpolato; l'ultimo passaggio rende nitida la grana, senza uscire dai colori dei
  texel vicini. Il lavoro usa metà del tempo che il gioco lascia libero: intanto si vede
  un filtro che raddrizza i contorni. I disegni pronti restano nella cartella dei salvataggi, in `texturecache` (al
  massimo 1 GB), e non si distribuiscono. Le scritte passano per una piccola rete nostra (`vk_texnet.cpp`), che tiene
  aperti i vuoti e interi i tratti sottili: ha imparato da caratteri liberi, mai da un gioco, con gli strumenti di
  `planetport/texture`. I filmati non convertiti e le texture che cambiano di continuo hanno un filtro più leggero.
- **Pacchetti di texture.** Chi ha un pacchetto fatto per gli emulatori (file `tex1_<misure>_<codice>_<formato>.png`, con
  il suo `pack.json`) lo mette nella cartella `textures`, accanto a `settings.ini`: scegliendo «Pacchetto» alla voce Texture quei disegni prendono il posto di
  quelli del gioco, e il resto è ridisegnato in 4K. Solo Vulkan e solo PNG; il codice è in
  `engine/runtime/gpu/texpack.cpp`. Senza file PNG nella cartella la scelta è spenta e la nota dice perché. PlanetPort non contiene e non distribuisce pacchetti.
- **Filmati in Full HD.** `planetport/filmati/converti.py` crea una copia dei filmati con Real-ESRGAN, sul computer di
  chi gioca e dal suo dump; il gioco la mostra al posto dell'originale (solo Vulkan) e serve ffmpeg. Le copie non si
  distribuiscono.
- **Controller.** PS4, PS5, Xbox One, Xbox Series X, Switch Pro e Switch 2 Pro, con tasti riassegnabili. Lo Switch 2 Pro
  funziona solo via USB e richiede libusb. Le prove usano controller simulati: quelli veri vanno ancora provati.
- **Aggiornamenti.** Spenti finché non li si accende. Leggono le release con tag `pc-vX.Y.Z` e il file
  `PlanetPort-windows-x64.tar.gz` (o `-linux-`): una cartella `PlanetPort/` con `planetport-pacchetto.txt`. Il pacchetto
  deve avere l'impronta SHA-256 dichiarata da GitHub, e non può contenere file del gioco né salvataggi. La versione è in
  `planetport/VERSION`.

## Prove

Senza il gioco, a ogni modifica:

- 2000 blocchi di istruzioni ARM casuali, tradotti e confrontati con Unicorn;
- un programma 3DS scritto da noi (`planetport/prova3ds`), tradotto ed eseguito: controlla grafica, movimento, tasto A
  e immagini identiche in due esecuzioni. Con Vulkan anche immagini intermedie, upscaling (anche AI) e schermo inferiore;
- la sostituzione dei filmati, con un filmato finto (`planetport/filmati/prova_filmati.py`);
- il launcher (`planetport/prova_launcher.py`): controller simulati, scelte salvate, copie dei
  salvataggi, aggiornamenti da un server locale.

Queste prove **non dimostrano che Robobot funzioni**. Per quello serve il dump, sul computer di chi lo possiede:
`engine/tests/games/0004000000183600/new-game.toml` avvia una partita nuova fino al filmato iniziale.

## Storia difficile

Una seconda storia, scelta nel launcher o nel menu in gioco, con un salvataggio suo (`story-hard/`). Le regole stanno in
`engine/runtime/story_rules.cpp` e valgono solo nella storia, non in Arena, Meta Knightmare e sottogiochi.

| Regola | Originale | Difficile |
|---|---|---|
| Danno a Kirby | con sconti quando ha poca vita | doppio, senza sconti |
| Cibo | intero | metà; il pomodoro Maxim resta pieno |
| Invulnerabilità dopo un colpo | 135 fotogrammi | 80 |
| Vita dei nemici comuni e dei mid-boss | 100% | 150% |
| Vita dei boss | 100%, meno dopo ogni sconfitta | 175%, sempre |

Con due giocatori la vita dei nemici cresce di un altro 50%. `RECOMP_STORY=hard` forza la modalità e
`RECOMP_STORY_TRACE=1` scrive nel log ogni colpo e ogni cura.

Con l'opzione **Scegli la storia nel gioco**, spenta di base, la domanda compare dopo la schermata del titolo
(`engine/runtime/story_choice.cpp`). Il cambio di storia passa da `story::change()`, che sposta anche la cartella del
salvataggio. `RECOMP_STORY_CHOICE=original` o `hard` risponde da sola, per le prove.

## Tappe

1. Motore importato e provato con il programma libero.
2. Robobot avviato su PC dal dump: menu, partita nuova e filmato iniziale riusciti il 24 dicembre 2026. Primo livello giocato per oltre tre minuti, non ancora completato.
3. Preparazione guidata su Windows, in italiano.
4. Porting su Android.
5. Prova su iPhone vero.
6. Gioco completato su PC, poi rifiniture: comandi, schermo unico, formati panoramici.

## Recomp Launcher

Il nome indica [RecompLauncher](https://github.com/elripalda/RecompLauncher). Per l'installazione guidata chiede un
`recomplauncher.json` in ogni pacchetto della release, accanto all'eseguibile
([istruzioni](https://github.com/elripalda/RecompLauncher/blob/main/docs/ADD-SUPPORT.md)).
PlanetPort è nel loro catalogo dal 28 dicembre 2026: [la pagina](https://recomplauncher.com/game/porting-kirby-planet-robobot).

Il profilo copre le quattro voci del "Supporto del launcher". Conta solo quello dentro una release:

- **Configurazione facile:** chi gioca sceglie la sua copia e il launcher avvia `PlanetPort.exe --prepare --game=<copia>`,
  la preparazione di sempre senza finestra (`preparazione::senza_finestra`). Dopo un aggiornamento la copia non serve più.
- **Dritto al gioco:** con `RECOMPLAUNCHER=1` il nostro launcher non compare mai, nemmeno dal menu della partita. Se manca
  del codice, il programma toglie `gioco.txt`: è un file di `done`, quindi alla partita dopo RecompLauncher rifà la
  preparazione da solo. Chi scarica da GitHub ha il launcher di sempre.
- **Impostazioni del gioco:** scritte in `settings.ini`. Una chiave nuova o cambiata va aggiornata anche nel profilo.
- **Salvataggi cloud:** la cartella del gioco in `{data}`.

`planetport/prova_preparazione.py` usa i comandi del profilo. Le immagini della pagina sono disegni nostri:
`branding/recomplauncher-sfondo.svg` (3840 × 1240) e `branding/recomplauncher-griglia.svg` (920 × 430).
