<p align="center">
  <img src="branding/banner.svg" alt="PlanetPort: ricompilazione nativa per PC, iPhone e Android, in sviluppo" width="100%">
</p>

<p align="center">
  <b>Kirby: Planet Robobot come programma nativo, senza emulatore.</b><br>
  Un progetto di appassionati, aperto a tutti, in italiano.
</p>

<p align="center">
  <a href="#a-che-punto-siamo">A che punto siamo</a> ·
  <a href="#come-funzionerà">Come funzionerà</a> ·
  <a href="#cosa-servirà-per-giocare">Cosa servirà</a> ·
  <a href="#partecipare">Partecipare</a> ·
  <a href="#in-english">English</a>
</p>

> **Il progetto è all'inizio: non c'è ancora nulla di giocabile da scaricare.** Per sapere quando esce
> la prima versione, premi **Watch** in alto, poi **Custom** e **Releases**.

## Che cos'è

PlanetPort vuole portare *Kirby: Planet Robobot*, uscito nel 2016 per Nintendo 3DS, su **PC, iPhone e
Android** con una **ricompilazione nativa**: il codice del gioco viene tradotto in un programma scritto
per il tuo dispositivo.

Un emulatore, invece, riproduce l'intera console mentre giochi. Una ricompilazione può essere più
leggera e permettere cose difficili da ottenere con un emulatore, come formati panoramici, più
fotogrammi al secondo e comandi ripensati per ogni schermo. Sono obiettivi, non funzioni già pronte.

## A che punto siamo

| Tappa | Stato |
|---|---|
| Nome, logo e presentazione | Fatto |
| Studio di fattibilità e scelta degli strumenti | [Fatto](docs/PROGETTO.md) |
| Motore avviato con un nostro programma di prova per 3DS, su Windows, Mac, Linux ed emulatore Android | Fatto |
| Robobot dal dump su Windows: menu, partita nuova e filmato iniziale | Fatto |
| Robobot: primo livello giocato per tre minuti su Windows, a circa 60 fps | Fatto |
| Launcher per PC, grafica migliorata e 120 fps, con il programma di prova | Fatto |
| Preparazione guidata su Windows: scegli il dump e PlanetPort fa il resto | Provata con Robobot su un PC Windows: circa 97 secondi dal dump al launcher pronto |
| Gioco completabile su PC | Da fare |
| App iPhone e Android senza gioco, a cui il computer aggiunge il gioco preparato dal dump | Provate con il nostro programma, su emulatore e simulatore |
| Kirby su un telefono vero | Da provare |

Non c'è una data di uscita. Questa tabella cambia solo quando una tappa è stata provata davvero.

### E la versione basata su emulatore?

Prima di ripartire da zero, PlanetPort era un'app costruita sull'emulatore
[Azahar](https://github.com/azahar-emu/azahar). Le build di prova che trovi in
[Releases](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/releases) sono di quella
versione: **non sono la ricompilazione** e non verranno sviluppate oltre. Il suo codice resta nella
[cronologia](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/tree/cba66f3).

## Come funzionerà

1. **Traduzione.** Uno strumento legge il codice ARM del gioco e lo trasforma in codice che si può
   compilare per PC, iPhone e Android.
2. **Parti native.** Le funzioni che sul 3DS svolge la console, cioè grafica, audio, comandi, file e
   salvataggi, vengono riscritte per i sistemi moderni.
3. **Il tuo gioco.** Livelli, musica e grafica arrivano dalla tua copia e non sono mai inclusi.

## Cosa servirà per giocare

Servirà il **dump della tua copia** di *Kirby: Planet Robobot*, estratto dalla tua console. Qui non
troverai mai la ROM, le chiavi, la grafica, la musica o il codice del gioco: non chiederli e non
allegarli.

Chi sviluppa può già compilare il motore: le istruzioni sono in [engine/README.md](engine/README.md).

## Partecipare

- **Segui il progetto:** una stella aiuta altri appassionati a trovarlo.
- **Dai una mano:** se conosci C o C++, il codice ARM, la grafica del 3DS o i formati dei file del
  gioco, apri una [issue](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/issues) e
  racconta su cosa vorresti lavorare.
- **Proponi un'idea:** scrivi in una issue che cosa vorresti trovare nella versione nativa.

## In English

PlanetPort aims to bring *Kirby: Planet Robobot* (Nintendo 3DS, 2016) to **PC, iPhone and Android** as
a **native recompilation**, not an emulator. **It is at a very early stage and there is nothing
playable to download yet.** The test builds in Releases belong to a previous, emulator-based version.
You will need a dump of your own copy: no ROM, keys or game assets are included. If you know C/C++,
ARM or 3DS internals, open an issue to help; English is welcome.

## Licenza e marchi

Il codice è libero, con licenza [EUPL-1.2](LICENSE). Il motore deriva da
[3dsrecomp](https://github.com/nathsou/3dsrecomp) di nathsou e dal
[ramo per Windows](https://github.com/tsapZ/3dsrecomp) di tsapZ: crediti e modifiche sono in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Il logo è originale; la scritta usa il carattere
[Outfit](https://github.com/Outfitio/Outfit-Fonts) (SIL Open Font License).

Kirby, Nintendo 3DS e i relativi marchi appartengono a Nintendo e HAL Laboratory. PlanetPort è un
progetto amatoriale, non affiliato a loro né approvato da loro.
