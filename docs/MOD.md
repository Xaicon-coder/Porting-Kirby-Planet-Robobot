# Mod (bozza per la 0.2)

Stato: nella 0.2 c'è la scheda **Mod** nel launcher (installate, acceso/spento, apri la cartella, GameBanana,
trascinamento) e nel menu F1 (installate, acceso/spento, apri la cartella). Non provata con GameBanana vero, con mod
vere, con Kirby, su Linux o su Mac. Le cartelle con caratteri non ASCII passate a `tar` non sono verificate su Windows.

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

## Scelte fatte

- GameBanana si interroga solo premendo "Mostra le mod di GameBanana", non aprendo la scheda.
- Nel menu F1 non c'è GameBanana: si installa dal launcher.
- Non ci sono ancora la casella di ricerca e le miniature nella schermata.
