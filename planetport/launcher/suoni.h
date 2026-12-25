// I suoni del launcher: poche note create al momento, nessun file. Senza un'uscita audio non succede niente.
#pragma once

namespace suoni {
enum Suono { APERTURA, SCELTA, CONFERMA, CAMBIO, INDIETRO, PARTENZA };
void apri();
void chiudi();  // (lascia finire la nota in corso, al massimo mezzo secondo)
void suona(Suono s, int nota = 0);  // nota: la posizione del riquadro, per SCELTA
}  // namespace suoni
