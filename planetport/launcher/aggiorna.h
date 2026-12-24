// Aggiornamenti di PlanetPort dalle release di GitHub. Nessuna richiesta parte finché il giocatore non lo chiede:
// a mano, o scegliendo il controllo all'avvio.
//
// Una versione per computer è una release pubblicata con tag pc-vX.Y.Z e un file PlanetPort-<sistema>-x64.tar.gz.
// Si installa solo sopra una copia nata da quel pacchetto (la riconosce da planetport-pacchetto.txt accanto al
// programma): chi compila dai sorgenti viene solo avvisato. Il pacchetto viene accettato se ha l'impronta SHA-256 che
// GitHub dichiara; i file del gioco e i salvataggi non vengono toccati, e se un file non si può sostituire tornano
// tutti quelli di prima.
#pragma once
#include <string>

namespace aggiorna {

enum class Fase { Fermo, Cerco, Aggiornato, Disponibile, Scarico, Installato, Errore };
struct Vista {
    Fase fase = Fase::Fermo;
    std::string versione;  // quella trovata
    std::string pagina;    // la sua pagina su GitHub
    std::string errore;
    float avanzamento = 0;  // 0-1, mentre scarica
};

const char *versione_attuale();
bool disponibile();   // questa build sa cercare gli aggiornamenti (non su Mac)
bool installabile();  // questa copia si può aggiornare da sola
void avvia(bool installa);  // cerca in secondo piano e, se `installa`, scarica e sostituisce i file
Vista vista();
void pulisci();  // toglie quello che resta dell'aggiornamento precedente
int da_riga_di_comando(bool installa);  // --cerca-aggiornamenti, --aggiorna: codice di uscita

bool piu_recente(const std::string &a, const std::string &b);  // "1.10.0" è più recente di "1.9"

}  // namespace aggiorna
