# Area: launcher, menu e comandi

## Obiettivo
Un launcher e un menu in partita chiari, che ricordino il 3DS ma sembrino un'uscita per Switch 2, leggeri anche sui PC
vecchi, e comandi che funzionino con qualsiasi controller.

## Stato
- **In `main`, non ancora pubblicati:** menu nuovo con F1 (PR 34, con la correzione degli schermi invertiti della PR 33);
  comandi di movimento, una voce per ogni spinta della levetta, tasti PlayStation, nomi delle risoluzioni fino al 4K (PR 26).
- **Provati con Kirby:** menu F1 a 60 e 120 fps, schermi non invertiti, movimento con la levetta destra.
- **PR 37 aperta** (`claude/project-thread-kqncxd`, `4f8412b`): voce "Stile grafico", Originale 3DS o Upscaling AI. Provata
  solo con il nostro programma: manca il cambio in partita con Kirby.
- **Non provati:** giroscopi veri, controller veri nel menu nuovo, mouse per il movimento, telefoni, computer vecchi.
- **Aperto:** nelle finestre piccole il menu copre quasi tutto il gioco.
- Un album di foto (F10) è solo una bozza fuori dal repository: proposta mai confermata dal proprietario.

## File coinvolti
`planetport/launcher/`, `planetport/prova_launcher.py`, `planetport/prova_movimento.py`, `recomplauncher.json`; in
`engine/runtime/`: `menu.cpp`, `menu_stick.h`, `motion.*`, `settings.*`, `lang.*`, `frontend.cpp`.

## Prossimo passo
Provare con Kirby il cambio di "Stile grafico" durante la partita, controllare la compilazione Mac e unire la PR 37. Poi:

1. la voce per i pacchetti di texture HD, quando il motore è in `main`: chiave `texture_packs`, visibile solo se c'è un
   pacchetto ([grafica](grafica.md));
2. la voce per lo schermo unico, quando esiste;
3. la copia di gioco del proprietario, da aggiornare una volta sola dopo le PR 35, 36 e 37, tenendone una di riserva.

## Finito quando
Proposta, da confermare: la PR 37 è in `main` dopo una prova con Kirby; ogni opzione si cambia da launcher e menu, in inglese
e in italiano; un controller Xbox e uno PlayStation veri funzionano nei menu; `prova_launcher.py` passa su Windows, Linux e Mac.

## Decisioni già prese
- Aspetto del launcher, sfondo e menu F1 approvati dal proprietario: non cambiarli. Le schermate nuove usano lo stesso stile
  (`scena.h`), niente riquadri sfumati o grafica "troppo AI".
- Nel repository solo disegni nostri, e Kirby non si disegna mai: compare solo dalla copia di chi gioca.
- F1 ed Esc aprono il menu. C'è un solo menu in partita, `menu.cpp`.
- Levetta: una spinta, una voce. Su PlayStation Cerchio conferma e Croce torna indietro; Xbox invariato.
- Risoluzioni con nomi noti: HD 3x, Full HD 5x, 2K 6x, 4K 9x, con la misura vera accanto.
- Lingua inglese di base, italiano se il sistema è in italiano. I testi passano da `lang::T`, mai prima dell'avvio di SDL.
- Chi arriva da Recomp Launcher non vede mai il nostro launcher; chi scarica da GitHub lo tiene.
- "AI" si mostra solo se `gpu::texture_filter_count()` vale 4. I livelli di qualità non cambiano lo stile grafico.
- Gli aggiornamenti automatici restano spenti finché non li si accende, e sempre spenti con `RECOMPLAUNCHER=1`.
