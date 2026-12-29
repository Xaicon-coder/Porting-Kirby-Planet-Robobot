# Area: stabilità e prestazioni

## Obiettivo
Il gioco non si chiude, non va lento e usa solo la memoria che serve, anche su PC modesti.

## Stato
- **Lentezza, PR 35** (`claude/project-thread-matnls`, `553e830`): su Windows il thread `timeouts` occupava un core intero.
  Nella prova automatica l'attesa vecchia occupa il 99% di un core, la nuova il 4%. Controlli verdi. Non provata con Kirby; non
  si sa se basta al giocatore che ha segnalato la lentezza (Ryzen 3 3200G, GTX 1070), che non ha ancora risposto.
- **Memoria, PR 36, bozza** (`claude/project-thread-ywlyz2`, `0f25552`): su Windows il gioco impegnava subito 4 GB, più 64 MB
  per thread. Con Kirby, a tempo simulato, il picco scende da 5238 a 769 MB, con 77 immagini identiche e nessuna chiusura.
  La RAM davvero occupata non cambia (circa 435 MB). Non verificati: tempo reale, qualche minuto in un livello, PC con poca
  memoria, unione con le PR 32, 33 e 34, e se quella prova arrivi davvero nel primo livello.
- **Chiusura rara 0xC0000005:** due casi, a circa 12 e 91 secondi dall'avvio. Poi 42 avvii da 100 secondi senza chiusure. Gli
  strumenti ASan e TSan sul nostro programma non mostrano nulla. Causa ignota.
- **"Won't run" di un giocatore** (0.1.1, Windows 10, i5-7200U, Intel HD 620, 8 GB): il launcher si apre, il gioco si chiude.
  Causa ignota. Ha allegato un log, mai letto, nell'area sviluppatori di Recomp Launcher.

## File coinvolti
In `engine/runtime/`: `kernel.cpp` (toccato da entrambe le pull request), `core.cpp`, `platform*`, `rt.h`; `alarm.*` e
`planetport/prova_attese.*` solo nella PR 35; `planetport/prova.py` nella PR 36.

## Prossimo passo
1. Misurare la PR 35 con Kirby, a PC fermo: fps e uso della CPU di ogni thread, principale compreso. Se va bene, unirla.
2. Portare `main` nella PR 36, giocare almeno 3 minuti in un livello in tempo reale, confrontare fps e memoria. Poi unirla.
3. Leggere il log del giocatore con il gioco che si chiude. Va scaricato dal proprietario.

## Finito quando
Proposta, da confermare: PR 35 e 36 in `main` dopo le misure con Kirby, senza perdita di fps; causa della chiusura sulla
Intel HD 620 trovata, e corretta o scritta tra i problemi noti; chiusura rara spiegata, oppure assente in una lunga serie di prove.

## Decisioni già prese
- Le segnalazioni dei giocatori hanno la precedenza sul resto.
- Prima si unisce la PR 35, poi la 36.
- Ai giocatori si risponde solo con il sì del proprietario.
- Su Windows non usare `pthread_attr_setstacksize` con pile grandi. Con la PR 36, `ReadFile` verso memoria del gioco non
  impegnata fallisce: prima serve `mem::commit`.
- I file `crash-<data>.txt` si leggono con l'eseguibile con i simboli della stessa versione: artifact `simboli-windows`, che
  GitHub conserva 90 giorni. Il proprietario ha una copia di quelli della 0.1.0 e della 0.1.1.
