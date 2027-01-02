<p align="center">
  <img src="branding/banner.it.svg" alt="PlanetPort: ricompilazione nativa per PC, iPhone e Android" width="100%">
</p>

<p align="center">
  <b>Kirby: Planet Robobot come programma nativo, senza emulatore.</b><br>
  Un progetto di appassionati, aperto a tutti.
</p>

<p align="center">
  <a href="README.md">English</a> · <b>Italiano</b>
</p>

<p align="center">
  <a href="#per-cominciare-su-windows">Per cominciare</a> ·
  <a href="#a-che-punto-siamo">A che punto siamo</a> ·
  <a href="#come-funziona">Come funziona</a> ·
  <a href="#cosa-serve-per-giocare">Cosa serve</a> ·
  <a href="#partecipare">Partecipare</a>
</p>

<p align="center">
  <a href="https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases/latest"><b>⬇ Scarica la beta</b></a> ·
  <a href="ROADMAP.md#italiano"><b>Roadmap: cosa c'è già e cosa arriva</b></a> ·
  <a href="https://recomplauncher.com/game/porting-kirby-planet-robobot">Prendilo su RecompLauncher</a>
</p>

<p align="center">
  <img src="branding/launcher-it.png" alt="Il launcher di PlanetPort: inizia, storia difficile, salvataggi e impostazioni" width="49%">
  <img src="branding/settings-it.png" alt="Le impostazioni grafiche: fotogrammi, risoluzione, bordi e ingrandimento" width="49%">
</p>

> **È una beta.** Serve il dump della tua copia europea. Il gioco non è ancora stato provato fino alla fine e le app per
> telefono sono sperimentali: leggi prima i [problemi noti](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases).

## Per cominciare su Windows

1. Scarica `PlanetPort-windows-x64.zip` da [Releases](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases/latest) ed estrai tutta la cartella.
2. Apri `PlanetPort.exe` e scegli il file del tuo gioco. PlanetPort lo traduce sul tuo computer, in circa un minuto e
   mezzo su un PC recente.
3. Gioca.

## Che cos'è

PlanetPort porta *Kirby: Planet Robobot*, uscito nel 2016 per Nintendo 3DS, su **PC, iPhone e
Android** con una **ricompilazione nativa**: il codice del gioco viene tradotto in un programma scritto
per il tuo dispositivo.

Un emulatore, invece, riproduce l'intera console mentre giochi. Una ricompilazione può essere più
leggera e permettere cose difficili da ottenere con un emulatore. Su Windows ci sono già i 120 fotogrammi
al secondo, una storia più difficile e il gioco in due a distanza, ancora sperimentale.

## A che punto siamo

| Tappa | Stato |
|---|---|
| Motore avviato con un nostro programma di prova per 3DS, su Windows, Mac, Linux ed emulatore Android | Fatto |
| Robobot dal dump su Windows: menu, partita nuova e filmato iniziale | Fatto |
| Robobot: primo livello giocato per tre minuti su Windows, a circa 60 fps | Fatto |
| Launcher per PC, grafica migliorata e 120 fps | Provati con Robobot nel primo livello |
| Storia difficile, con un salvataggio separato | Provata nel primo livello e contro due boss |
| Gioco in due a distanza | Provato sullo stesso computer; tra due case da provare |
| Preparazione guidata su Windows: scegli il dump e PlanetPort fa il resto | Provata con Robobot su un PC Windows: circa 97 secondi dal dump al launcher pronto |
| Gioco completabile su PC | Da fare |
| App iPhone e Android senza gioco, a cui il computer aggiunge il gioco preparato dal dump | Provate con il nostro programma, su emulatore e simulatore |
| Kirby su un telefono vero | Il gioco si compila per Android e iPhone; l'avvio è da provare |

Questa tabella cambia solo quando una tappa è stata provata davvero.

### E la versione basata su emulatore?

Prima di ripartire da zero, PlanetPort era un'app costruita sull'emulatore
[Azahar](https://github.com/azahar-emu/azahar). Non viene più sviluppata né distribuita; il suo codice resta nella
[cronologia](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/tree/cba66f3).

## Roadmap

**Già nel gioco:** texture Full HD e 4K, pacchetti di texture, mod e skin, risoluzione fino al 4K, 120 fotogrammi al
secondo, grafica preparata al primo avvio, "Ritardo minimo", schermo intero con le proporzioni del gioco, comandi da
configurare, controlli di movimento, obiettivi, storia difficile e gioco in due online, ancora sperimentale.

**Prossima, la 0.2.5:** Linux e Mac.

**Più avanti, senza una data:** tutto su un solo schermo, schermi 16:9 e più larghi, 3D, grafica nuova oltre il livello
1-1 e la versione americana del gioco.

**Chieste, non decise:** HDR, amiibo e StreetPass.

Dove si trova ogni funzione e cosa non è ancora provato: [roadmap completa](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/blob/main/ROADMAP.md#italiano).

## Come funziona

1. **Traduzione.** Uno strumento legge il codice ARM del gioco e lo trasforma in codice che si può
   compilare per PC, iPhone e Android.
2. **Parti native.** Le funzioni che sul 3DS svolge la console, cioè grafica, audio, comandi, file e
   salvataggi, vengono riscritte per i sistemi moderni.
3. **Il tuo gioco.** Livelli, musica e grafica arrivano dalla tua copia e non sono mai inclusi.

## Cosa serve per giocare

Serve il **dump della tua copia** europea di *Kirby: Planet Robobot*, estratto dalla tua console. Qui non
troverai mai la ROM, le chiavi, la grafica, la musica o il codice del gioco: non chiederli e non
allegarli.

PlanetPort legge sia i file **`.3ds` sia i `.cia`**, e anche `.cci`, `.cxi` e `.app`. Quando copi il gioco dalla console
scegli il formato decifrato. Un file cifrato funziona solo con le chiavi della tua console (`boot9.bin`, `aes_keys.txt`)
accanto.

Chi sviluppa può già compilare il motore: le istruzioni sono in [engine/README.md](engine/README.md).

## Partecipare

- **Segui il progetto:** una stella aiuta altri appassionati a trovarlo.
- **Dai una mano:** se conosci C o C++, il codice ARM, la grafica del 3DS o i formati dei file del
  gioco, apri una [issue](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/issues) e
  racconta su cosa vorresti lavorare.
- **Proponi un'idea:** scrivi in una issue che cosa vorresti trovare nella versione nativa.

## Licenza e marchi

Il codice è libero, con licenza [EUPL-1.2](LICENSE). Il motore deriva da
[3dsrecomp](https://github.com/nathsou/3dsrecomp) di nathsou e dal
[ramo per Windows](https://github.com/tsapZ/3dsrecomp) di tsapZ: crediti e modifiche sono in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Il logo è originale; la scritta usa il carattere
[Outfit](https://github.com/Outfitio/Outfit-Fonts) (SIL Open Font License).

Kirby, Nintendo 3DS e i relativi marchi appartengono a Nintendo e HAL Laboratory. PlanetPort è un
progetto amatoriale, non affiliato a loro né approvato da loro.
