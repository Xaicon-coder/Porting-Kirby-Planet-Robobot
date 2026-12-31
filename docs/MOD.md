# Mod (bozza per la 0.2)

Stato: il codice dell'elenco e dell'installazione c'è e passa `planetport/prova_gamebanana.py` su Windows, con risposte e
archivi inventati. Non è ancora nel programma, non ha schermate, il motore non legge ancora `mods/`, e non è stato
provato con GameBanana vero, con mod vere, con Kirby, su Linux o su Mac.

## Cosa fa (`planetport/launcher/mods*`)

- **Elenco** (`gbmods::elenco`): nome, autore, categoria, pagina, miniatura. Si chiede solo aprendo la schermata; la
  risposta resta in copia e serve senza rete (`dalla_copia`). Le voci nascoste o con avvisi sui contenuti non compaiono.
- **Scheda** (`gbmods::scheda`): licenza, file, dimensione, MD5, esito del controllo. La licenza c'è solo qui: l'elenco di
  GameBanana non la dà, quindi si legge quando il giocatore sceglie una mod.
- **Installazione**: solo file con analisi `ok` e antivirus `clean`, MD5 uguale, estratti solo quelli sotto `romfs` in
  `mods/<nome>/romfs/`. Rifiutati: percorsi fuori cartella, collegamenti, più varianti nello stesso archivio.
  Con `code.ips`, `code.bps` o `code.bin`: "non compatibile".
- Installate, accese e spente le tiene il motore (`mods_list`, `mods_turn`, `mod.<nome>=0` in `settings.ini`): vedi `MODS.md`.

## Launcher e menu F1: la stessa parte

Le due schermate usano solo `gbmods::stato` (`mods_stato.h`): `apri`, `cerca`, `scegli`, `installa`, `trascina`, e `vista()` da rileggere a ogni fotogramma. Non disegna niente. Il menu F1 serve a chi arriva da Recomp Launcher, che il
nostro launcher non lo vede: ha quindi elenco e installazione, non solo acceso e spento.

Prima versione: elenco, ricerca, installa, trascina, acceso/spento. Dopo: controllo degli aggiornamenti delle mod. Le
idee vengono dalle note 2.0 di Dusklight, non il codice né la grafica.

In entrambe le schermate, quando `da_riavviare` è vero: "Le mod valgono dal prossimo avvio del gioco." /
"Mods apply the next time the game starts.". Nel menu F1, sotto, la voce "Riavvia il gioco".

## Archivi: nessuna libreria nuova, per ora

Si usa il `tar` di libarchive del sistema. Visto su questo PC: Windows 11, bsdtar 3.8.9; lo `.zip` e il `.7z` sono
provati, il `.rar` no (non si può creare un archivio finto). Su Windows 10 il supporto a `.7z`/`.rar` non è verificato.
Su Linux serve `bsdtar`. Se non bastasse: **libarchive** (BSD a 2 clausole, compatibile con EUPL-1.2), circa 0,9 MB la
DLL di MSYS2 senza contare le sue dipendenze.

## Regole di GameBanana: non chiaro

Nei [termini di servizio](https://gamebanana.com/wikis/334), cercati per parole chiave e non letti per intero, non ho
trovato nulla su API o programmi esterni. La pagina [API](https://gamebanana.com/wikis/1899) invita a scrivere programmi
("Write programs that access our data!"), ma `apiv11`, usata qui, è quella interna del sito e non ha condizioni
pubblicate che io abbia trovato. Prima di pubblicare conviene chiedere a GameBanana.

## Da decidere

- La prima mod dell'elenco (29/12/2026) non ha una cartella `romfs`: i suoi percorsi partono da `<Mod>/mint/`. Oggi
  verrebbe rifiutata. Quante delle 35 siano così, o compatibili, non è noto.
- Miniature: sono `.jpg` e il programma non ha un lettore JPEG. Proposta: `stb_image.h` (pubblico dominio o MIT), un
  solo file sorgente. Non scaricato.

## Dove si aggancia

1. `engine/CMakeLists.txt`: `mods_rete.cpp`, `mods_installa.cpp` e `mods_stato.cpp` accanto ad `aggiorna.cpp`.
2. `launcher_pc.cpp`: scheda **Mods** dopo Launcher, stesso stile (`scena.h`). In alto "Installate" (acceso/spento),
   sotto "Da GameBanana". Aprendola parte `elenco` su un thread; righe nome + autore, miniatura a destra. Scegliendo:
   scheda con licenza e file, riga "Installa (x MB)", "Apri la pagina". Testi:
   - "Senza rete: questo è l'elenco salvato." / "Offline: this is the saved list."
   - "Non riesco a raggiungere GameBanana." / "Can't reach GameBanana."
   - Un archivio trascinato sulla finestra (`SDL_EVENT_DROP_FILE`, oggi usato per il dump) va a `installa_archivio`
     quando la scheda Mods è aperta.
   - Cartelle: `kernel::config_root() + "/mods"` e `"/mods-copia"`.
3. `menu.cpp`, dopo il lavoro sulle texture: voce **Mod / Mods** nella pagina principale, prima di "Riavvia il gioco".
   Pagina con due parti, come nel launcher: "Installate" (una riga per mod, "Accesa/Spenta", "Apri la cartella" con
   `SDL_OpenURL` e `file:///`) e "Da GameBanana" (riga "Cerca", poi l'elenco; scegliendo, licenza, file e
   "Installa (x MB)"). Si installa senza uscire dal gioco. L'archivio lasciato sulla finestra va a `trascina` mentre la
   pagina è aperta. Senza mod: "Nessuna mod installata." / "No mods installed.". Serve una casella di testo per la
   ricerca (il menu ne ha già il supporto per la tastiera; col solo controller non è verificato come si scrive).
4. Area gioco (`fs.cpp`): leggere i file di `mods/<nome>/romfs/` al posto di quelli del gioco, saltando le cartelle con
   `disattivata`, e decidere l'ordine quando due mod cambiano lo stesso file.
