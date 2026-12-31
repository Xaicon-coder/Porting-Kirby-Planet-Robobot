# Stato al 29 dicembre 2026

Fotografia di `main` al commit `a446992`. Versione pubblicata: **0.1.1 beta** (tag `pc-v0.1.1`, commit `d5c9073`).
Dopo questa fotografia sono state unite in `main` le PR 35, 36, 40 e 42 (`fe83165`): dove le tabelle più sotto le danno
per aperte o da correggere, vale l'ordine dei lavori. Aree: [grafica](grafica.md), [launcher](launcher.md), [gioco](gioco.md),
[stabilità](stabilita.md), [distribuzione](distribuzione.md).

**Come leggere questo file.** Rami, pull request, compilazioni e codice sono stati ricontrollati su GitHub il 29 dicembre.
Le prove con Kirby vengono invece dagli appunti di lavoro: sono state fatte su un solo PC Windows (Ryzen 7 7800X3D,
RTX 5070 Ti) e non sono state ripetute per scrivere questo file.

## Ordine dei lavori

Deciso il 29 dicembre; lo aggiorna la chat che coordina le aree. Una PR si unisce solo dopo una prova con Kirby e con il
sì del proprietario.

| # | Lavoro | Area | Stato |
|---|---|---|---|
| 1 | PR 35: misurare con Kirby fps e CPU per thread, poi unirla | stabilità | misurata con Kirby e unita in `main` il 29 dicembre |
| 2 | PR 36: meno memoria (con Kirby da 5,5 a 1 GB impegnati, stessi fps) | stabilità | unita in `main` il 29 dicembre; da provare su un PC con poca RAM |
| 3 | PR 37: stile grafico (cambio provato con Kirby da menu e launcher) | launcher | unita in `main` il 29 dicembre; Mac non verificato |
| 4 | Difetti dell'upscaling AI, poi schermi 16:9 e 21:9 (nella 0.2), texture HD, schermo unico, 3D | grafica | difetti dell'AI corretti e uniti in `main` il 30 dicembre (fps finali non rimisurati); texture HD in corso, il resto in attesa |
| 5 | Storia normale oltre il primo livello, con il proprietario | gioco | in attesa |
| 6 | Versione 0.2 | distribuzione | dopo le altre |
| 7 | Motore grafico nuovo | grafica | **anticipato il 30 dicembre: subito dopo la 0.1.2**, prima di schermi larghi, 3D e mod. Si comincia con una prova sull'inizio del livello 1-1 (ombre morbide, luce per pixel, ombre di contatto, bordi lisci); il resto si riscrive solo se la prova convince il proprietario |
| 8 | Supporto alla versione americana del gioco (richiesto da un giocatore) | gioco | tra le ultime cose |
| 9 | Niente scatti e meno ritardo dei comandi (chiesto dal proprietario il 30 dicembre) | stabilità | **priorità alta, accanto al motore nuovo.** Shader preparati al primo avvio con una schermata di caricamento, e uno shader generico di riserva per quelli mai visti; ritardo tra tasto e immagine da misurare e poi ridurre |
| 10 | Icone dei tasti secondo il controller collegato: ✕ ○ □ △ con PlayStation, A B X Y con Xbox, e così per gli altri (chiesto dal proprietario il 30 dicembre) | launcher e grafica | da fare, non iniziato |

Ancora da pubblicare anche le versioni per **Linux** e **Mac** (area distribuzione; nella versione intermedia **0.2.5**, dopo la 0.2).
Il motore si compila e si prova con il nostro programma; con Kirby non sono provate.

**Ottimizzazione e impostazioni (dalla 0.2, richiesta del proprietario):** chiunque deve poter giocare. Oggi i livelli sono
quattro (Leggera, Equilibrata, Alta, Massima) e il più basso parte da 2×. Nella 0.2: Molto bassa (1×, senza bordi levigati,
filtro e AI spenti), Bassa, Media, Alta e Ultra; scelta automatica al primo avvio secondo la scheda video; ogni voce anche
regolabile da sola, con scritto quanto pesa. Si misura su una scheda integrata prima di scegliere cosa ottimizzare.
Nella 0.4 resta la versione leggera per dispositivi vecchi.

**Mod e texture personalizzate (0.2):** i pacchetti di texture sono nella PR 41 (issue 29); le mod che sostituiscono i file
del gioco sono da fare (issue 38). Nessuna mod o immagine viene inclusa: le mette il giocatore.
Si trovano e si condividono su GameBanana (pagina del gioco 6912, 35 mod il 30 dicembre), non nel nostro repository, perché
di solito contengono file del gioco. Tre modi per arrivarci: la scheda Mods di Recomp Launcher (chiave `mods` di
`recomplauncher.json`), un elenco leggero nel nostro launcher, e nel menu F1 acceso/spento per tutti.

**Chiusura `0xC0000005` con la finestra ridotta a icona:** causa trovata e corretta (PR 42, unita il 29 dicembre; presente
anche nella 0.1.1). Non è verificato che sia la stessa della chiusura rara vista in passato.

**Prima della 0.1.2:** chiave Android e prova del pacchetto finale con Kirby. Mac e iPhone sono riusciti su `main` (`9a08139`, PR 43).

**Prima versione da pubblicare: 0.1.2**, piccola, dopo i punti 1 e 2 provati con Kirby. Si compila da `main`: comprende menu F1, comandi,
obiettivi e upscaling AI; i difetti dell'AI vanno scritti nelle note di versione. Prima di compilarla va inserita la
chiave di firma Android nei secrets (lo fa il proprietario).

Le segnalazioni dei giocatori hanno la precedenza: se ne arriva una urgente, l'ordine cambia.

## Funziona ed è provato

Con Kirby, su quel PC:

- preparazione dal dump `.3ds` e `.cia`, menu, filmato iniziale, primo livello per alcuni minuti a circa 60 fps, salvataggi;
- pacchetto pubblicato 0.1.1, simulando l'avvio da Recomp Launcher; poi avviato dal proprietario dal programma vero;
- storia difficile nel primo livello e contro due boss; scelta della storia nel gioco;
- gioco in due nel Livello 1, con entrambi i programmi sullo stesso PC;
- in `main`, dopo la 0.1.1: menu con F1, schermi non più invertiti, risoluzioni fino al 4K a 60 fps, movimento con la
  levetta destra, upscaling AI nel menu e all'inizio del primo livello.

Senza Kirby, a ogni modifica, con il nostro programma per 3DS: Windows, Linux, Mac, emulatore Android, simulatore iPhone.

## Non provato

- Il gioco dall'inizio alla fine, i boss oltre a quelli citati, i livelli di volo, Arena e sottogiochi.
- Kirby su un telefono Android o su un iPhone vero.
- Il gioco in due tra due case, con un router vero, e contro i boss.
- Giroscopi veri, controller veri nel menu nuovo, mouse per il movimento.
- PC lenti o vecchi, PC con poca memoria, altre schede video.
- Il giro completo della configurazione facile e gli obiettivi dentro il vero Recomp Launcher: nessuna prova registrata.
- Le pull request 35, 36 e 37 insieme. Si uniscono senza conflitti di testo, ma insieme non sono state compilate.

## Problemi aperti

| Problema | Che cosa si sa | Area |
|---|---|---|
| Il gioco si chiude da solo, di rado (0xC0000005) | visto 2 volte, poi 42 avvii senza; causa ignota | stabilità |
| Un giocatore: il gioco si chiude all'avvio (Intel HD 620, 8 GB) | causa ignota; il log allegato non è stato letto | stabilità |
| Un giocatore: molto lento anche al minimo (Ryzen 3 3200G, GTX 1070) | trovato un difetto (PR 35); non si sa se basta | stabilità |
| 5,1-5,7 GB impegnati su Windows | causa trovata, correzione nella PR 36 | stabilità |
| Un giocatore: qualche texture difettosa (RTX 4090) | non riprodotto; non si sa dove | grafica |
| Upscaling AI: righe sottili, contorni, macchioline, stacco nel terreno, scatti nelle scene della storia | correzione solo in Python | grafica |
| Menu in partita che copre quasi tutto nelle finestre piccole | visto, non corretto | launcher |
| Schermi invertiti con Tab o clic della levetta destra, nella 0.1.1 | corretto in `main`, non pubblicato | launcher |
| Gli APK non si aggiornano l'uno sull'altro | manca la chiave Android nei secrets del repository | distribuzione |

Richieste dei giocatori: [29](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/issues/29) texture HD,
[30](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/issues/30) schermo unico,
[31](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/issues/31) 3D stereoscopico,
[38](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/issues/38) mod degli aspetti (decisa per la 0.2). Su Recomp
Launcher, anche il supporto alle versioni non europee: nessun lavoro iniziato.

## Compilazioni fallite

| Compilazione | Che cosa è fallito | Perché |
|---|---|---|
| [PR 37](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/actions/runs/52501700132) e [`main` a446992](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/actions/runs/52501391050) | Mac e iPhone annullati; il resto riuscito | GitHub non aveva Mac liberi ("not acquired by Runner"). Rilanciate il 29 dicembre: esito non ancora noto alla scrittura di questo file |
| [`main` 7d39b84](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/actions/runs/52496030471) | Windows, prova del launcher; Mac annullato | l'aggiornamento non ha potuto sostituire `prova3ds.exe`: file in uso da un altro processo. Non ricomparso nelle esecuzioni Windows successive; causa precisa non verificata |
| [`main` d5c9073](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/actions/runs/52350525557) | Android sull'emulatore; Mac annullato | "Android activity has been destroyed" all'apertura della finestra. Lo stesso commit è riuscito nel lavoro Release; causa non verificata |
| [ramo della PR 20](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/actions/runs/51930172381) | collegamento dell'app iPhone | una cartella aveva lo stesso nome del programma, `PlanetPort`; corretto in `45ce3f1` |

Molti altri lavori rossi del 26-29 dicembre hanno solo il Mac annullato. Rimedio: rilanciare i soli lavori falliti. Le
esecuzioni "cancelled" di un ramo sono state sostituite da un commit più nuovo.

## Rami e pull request aperti

| Ramo | Pull request | Stato |
|---|---|---|
| `claude/project-thread-matnls` (`553e830`) | [35](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/pull/35), lentezza | controlli verdi; da misurare con Kirby |
| `claude/project-thread-ywlyz2` (`0f25552`) | [36](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/pull/36), memoria, bozza | controlli verdi; da provare in tempo reale e con `main` attuale |
| `claude/project-thread-kqncxd` (`4f8412b`) | [37](https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot/pull/37), stile grafico | da provare il cambio con Kirby; per il Mac vedi sopra |
| `claude/project-thread-fxkjnk` (`c914edb`) | nessuna | script Python per i difetti dell'AI; il codice del motore è già in `main` |

Gli altri rami `claude/project-thread-*` non hanno commit fuori da `main`, tranne quello di questi documenti.

**Codice che non è nel repository, per scelta del proprietario:** due modifiche per le texture HD e per le prove del 3D.
Vanno chieste a lui prima di lavorarci ([grafica](grafica.md)).

## Documenti da aggiornare

- `PROGETTO.md`: dice "fino a 8 volte" la risoluzione (ora 9, il 4K) e l'elenco delle tappe è indietro.
- `engine/README.md`: dice che `games/0004000000183600/` è vuoto, ma `dispatched.txt` contiene già voci.
- `MULTIPLAYER.md`: descrive solo la strada dal menu in partita; c'è anche "Gioca in due" nel launcher.
