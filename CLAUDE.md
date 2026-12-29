# PlanetPort

*Kirby: Planet Robobot* come programma nativo per Windows, Android e iPhone, ricompilato dal dump di chi gioca, senza emulatore.
Scelte tecniche e funzionamento: [docs/PROGETTO.md](docs/PROGETTO.md). Stato: [docs/passaggio/STATO.md](docs/passaggio/STATO.md).
Prima di lavorare leggi il file della tua area in `docs/passaggio/`: grafica, launcher, gioco, stabilita, distribuzione.

## Struttura
- `engine/`: motore derivato da 3dsrecomp. `tools/` traduce ARM in C, `runtime/` sostituisce la console.
- `planetport/`: parti nostre: launcher, preparazione, rete, telefoni, filmati, texture e prove.
- `docs/`: progetto, multiplayer, note di versione (`release/`), passaggio. `branding/`: logo e immagini.
- `.github/workflows/`: `motore.yml` compila e prova tutto, `release.yml` crea la bozza di una versione.

## Compilare e provare
- Librerie per sistema: [engine/README.md](engine/README.md); versioni esatte in `motore.yml`. Su Windows si usa MSYS2 CLANG64.
- Senza il gioco si usa il nostro programma per 3DS: `make -C planetport/prova3ds` (serve devkitARM), oppure l'artifact
  `prova3ds` di una compilazione su GitHub. Poi, dalla radice e in quest'ordine:
  - `python3 planetport/prova.py prova3ds.3dsx --gpu sw` (oppure `vulkan`): compila ed esegue
  - `python3 planetport/prova_launcher.py`, `prova_obiettivi.py`, `prova_movimento.py`, `prova_due.py` (la rete va compilata prima)
- Con il gioco, da `engine/`: `python3 tools/port.py <dump> kirbypr`, poi `./build-kirbypr/kirbypr data/kirbypr`.
- Le prove automatiche non dimostrano che Kirby funzioni: per quello serve una prova con il dump.

## Regole
- Il repository è pubblico: mai ROM, chiavi, codice generato, immagini o texture del gioco, dati personali, percorsi di PC.
- Lavora su un ramo e apri una pull request verso `main`. Non unire modifiche non provate.
- Pubblicare una versione o rispondere ai giocatori: solo con il sì del proprietario.
- Ciò che non è stato controllato si scrive "non verificato". Mai "primo al mondo": esistono altre ricompilazioni di Robobot.
- Testi pubblici (README, note di versione, launcher, menu): prima in inglese, poi in italiano. Con il proprietario si parla in italiano.
- Motore EUPL-1.2: conserva i crediti in `THIRD_PARTY_NOTICES.md`. Da progetti GPL (Azahar, Inhale) solo idee, non codice.
- Le prove con Kirby usano una copia dei salvataggi, mai quelli veri.
- Una chiave nuova o cambiata in `settings.ini` va aggiornata anche in `recomplauncher.json`.
- `kernel.cpp`, `frontend.cpp`, `vulkan.cpp`, `menu.cpp` e `settings.*` servono a più aree: controlla le pull request aperte.
