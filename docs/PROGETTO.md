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
| Windows | un programma che riceve il dump, traduce e compila con un compilatore incluso | dimensione e tempi |
| Android | app senza gioco, più la parte tradotta compilata per ARM64 | grafica Vulkan e prestazioni su un telefono vero; la CI prova l'emulatore con la grafica software |
| iPhone | app senza gioco, più la parte tradotta come libreria, preparata sul computer e firmata da chi la installa | firma e memoria riservata su un iPhone vero |

## Prove

Senza il gioco, a ogni modifica:

- 2000 blocchi di istruzioni ARM casuali, tradotti e confrontati con Unicorn;
- un programma 3DS scritto da noi (`planetport/prova3ds`), tradotto ed eseguito: controlla grafica, movimento, tasto A
  e immagini identiche in due esecuzioni.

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
([istruzioni](https://github.com/elripalda/RecompLauncher/blob/main/docs/ADD-SUPPORT.md)). La richiesta parte solo
quando esiste una release di PlanetPort che avvia il gioco dal dump.
