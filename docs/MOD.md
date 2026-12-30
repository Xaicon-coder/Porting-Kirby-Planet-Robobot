# Mod (bozza per la 0.2)

Stato: il codice dell'elenco e dell'installazione c'è e passa `planetport/prova_mods.py` su Windows, con risposte e
archivi inventati. Non è ancora nel programma, non ha schermate, il motore non legge ancora `mods/`, e non è stato
provato con GameBanana vero, con mod vere, con Kirby, su Linux o su Mac.

## Cosa fa (`planetport/launcher/mods*`)

- **Elenco** (`mods::elenco`): nome, autore, categoria, pagina, miniatura. Si chiede solo aprendo la schermata; la
  risposta resta in copia e serve senza rete (`dalla_copia`). Le voci nascoste o con avvisi sui contenuti non compaiono.
- **Scheda** (`mods::scheda`): licenza, file, dimensione, MD5, esito del controllo. La licenza c'è solo qui: l'elenco di
  GameBanana non la dà, quindi si legge quando il giocatore sceglie una mod.
- **Installazione**: solo file con analisi `ok` e antivirus `clean`, MD5 uguale, estratti solo quelli sotto `romfs` in
  `mods/<nome>/romfs/`. Rifiutati: percorsi fuori cartella, collegamenti, più varianti nello stesso archivio.
  Con `code.ips`, `code.bps` o `code.bin`: "non compatibile".
- Il file `mods/<nome>/disattivata` spegne una mod senza cancellarla (proposta, da concordare con l'area gioco).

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

1. `engine/CMakeLists.txt`: `mods_rete.cpp` e `mods_installa.cpp` accanto ad `aggiorna.cpp`.
2. `launcher_pc.cpp`: scheda **Mods** dopo Launcher, stesso stile (`scena.h`). In alto "Installate" (acceso/spento),
   sotto "Da GameBanana". Aprendola parte `elenco` su un thread; righe nome + autore, miniatura a destra. Scegliendo:
   scheda con licenza e file, riga "Installa (x MB)", "Apri la pagina". Testi:
   - "Senza rete: questo è l'elenco salvato." / "Offline: this is the saved list."
   - "Non riesco a raggiungere GameBanana." / "Can't reach GameBanana."
   - Un archivio trascinato sulla finestra (`SDL_EVENT_DROP_FILE`, oggi usato per il dump) va a `installa_archivio`
     quando la scheda Mods è aperta.
   - Cartelle: `kernel::config_root() + "/mods"` e `"/mods-copia"`.
3. `menu.cpp`, dopo il lavoro sulle texture: voce **Mod / Mods** nella pagina principale, prima di "Riavvia il gioco".
   Pagina: una riga per mod installata con "Accesa/Spenta" (`attiva`), "Apri la cartella" (`SDL_OpenURL` con
   `file:///`), nota "Vale dopo un riavvio." / "Applies after a restart.". Senza mod: "Nessuna mod installata." /
   "No mods installed.". Nel menu non si scarica niente: serve anche a chi arriva da Recomp Launcher.
4. Area gioco (`fs.cpp`): leggere i file di `mods/<nome>/romfs/` al posto di quelli del gioco, saltando le cartelle con
   `disattivata`, e decidere l'ordine quando due mod cambiano lo stesso file.
