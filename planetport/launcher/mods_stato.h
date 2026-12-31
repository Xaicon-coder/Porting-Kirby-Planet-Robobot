// Quello che una schermata delle mod mostra e può chiedere, senza disegnare niente: lo usano allo stesso modo il
// launcher e il menu F1. Le richieste tornano subito e lavorano su un altro thread; la schermata rilegge vista() a
// ogni fotogramma. Una richiesta arrivata mentre ce n'è un'altra in corso non parte (ritorna false).
#pragma once
#include "mods_gb.h"

namespace gbmods::stato {

struct Vista {
    bool lavora = false;       // una richiesta è in corso
    Elenco elenco;             // vuoto finché non si chiama apri()
    long long scelta = 0;      // la mod di cui c'è la scheda (0: nessuna)
    Scheda scheda;
    bool fatto = false;        // c'è l'esito dell'ultima installazione
    Risultato esito;
    bool da_riavviare = false;  // le mod sono cambiate: valgono dal prossimo avvio del gioco
};

// `mods` e `copia` come in mods_gb.h
void cartelle(const std::filesystem::path &mods, const std::filesystem::path &copia);
Vista vista();

bool apri();                    // chiede l'elenco (solo quando il giocatore apre la schermata)
bool scegli(long long id);      // chiede la scheda di una voce dell'elenco
bool installa(long long file);  // scarica e installa un file della scheda scelta
bool trascina(const std::filesystem::path &archivio);  // un archivio lasciato sulla finestra

// le voci il cui nome, autore o categoria contiene ogni parola di `testo` (maiuscole e minuscole sono uguali)
std::vector<Voce> cerca(const std::vector<Voce> &voci, const std::string &testo);

}  // namespace gbmods::stato
