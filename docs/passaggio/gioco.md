# Area: gioco, modalità e obiettivi

## Obiettivo
Robobot giocabile dall'inizio alla fine su PC, nella storia normale e in quella difficile, da soli o in due, con obiettivi che
scattano al momento giusto.

## Stato
- **Storia normale:** provati menu, filmato iniziale e primo livello. Il gioco completo non è mai stato giocato con PlanetPort.
- **Storia difficile:** pubblicata, con salvataggio separato e scelta nel gioco facoltativa. Provati il primo livello, due boss
  (Whispyborg e Bonkers, con i colpi di Kirby rinforzati per la prova) e un colpo nel robot. Non provati gli altri boss e il finale.
- **Gioco in due:** pubblicato come sperimentale. Provato nel Livello 1 sullo stesso PC, anche in storia difficile. Mai provati
  due case, un router vero, controller veri del secondo giocatore, boss, resto della storia.
- **Obiettivi:** 23, in `main` (PR 27), non ancora pubblicati. Provati con Kirby il boss dell'area 1 e il decimo cubo (questo
  chiamando a mano le funzioni del gioco). Gli altri non sono verificati.
- **Mod dei giocatori** (issue 38, per la 0.2): scritte nel motore, spiegate in `MODS.md`, provate con `prova_mods.py` e file
  inventati. Mai provate con Kirby; manca la schermata nel launcher (`mods_list` e `mods_turn` in `settings.h`).
- **Non iniziati:** cronometro, passaggio dei salvataggi tra PC e telefono.

## File coinvolti
In `engine/runtime/`: `story.*`, `story_rules.cpp`, `story_choice.*`, `coop.*`, `kirby2.*`, `goals*`. Poi `planetport/rete/`,
`planetport/obiettivi/`, `planetport/prova_due.py`, `planetport/prova_obiettivi.py`, `docs/MULTIPLAYER.md` e
`engine/games/0004000000183600/dispatched.txt`.

## Prossimo passo
Giocare la storia normale oltre il primo livello, annotando livello per livello chiusure, difetti e obiettivi scattati. Serve
il proprietario, con la sua copia del gioco. Per il gioco in due serve anche un secondo computer in un'altra casa.

## Finito quando
Proposta, da confermare: storia normale e difficile completate, con Arena e sottogiochi; ogni obiettivo visto scattare da una
partita vera; almeno un livello e un boss giocati in due tra due case.

## Decisioni già prese
- Storia difficile: stessa storia, molto più dura. Danno doppio, cibo dimezzato, nemici e mid-boss +50% di vita, boss +75%,
  altro +50% in due. Tabella in `PROGETTO.md`. I boss EX nella storia restano spenti (`kExBosses`).
- La scelta della storia nel gioco è spenta di base (`story_choice`).
- In due, il gioco gira solo dal primo giocatore, che manda immagini e audio; il secondo non ha bisogno del gioco. Il secondo
  Kirby fa tutto tranne salire sul robot. Non scrivere che via Internet è garantito.
- La memoria del secondo Kirby si riserva all'avvio (`PLANETPORT_COOP=1`): per questo il gioco si riavvia.
- Gli obiettivi restano visibili anche senza Recomp Launcher. L'obiettivo di un cubo può scattare poco prima del salvataggio.
- Cambiare `dispatched.txt` obbliga chi ha già preparato il gioco a rifare la preparazione.
