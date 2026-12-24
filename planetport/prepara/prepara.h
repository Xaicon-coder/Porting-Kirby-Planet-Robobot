// Preparazione guidata: dal dump di chi gioca al gioco pronto, senza installare niente. Legge il dump
// (engine/runtime/setup.h), traduce il codice e lo compila (prepara.py) in una libreria accanto ai file del gioco.
// Tutto avviene su questo computer, in processi separati: la finestra resta viva e si può annullare.
#pragma once
#include <string>

namespace preparazione {

enum class Serve { Niente, Dump, Codice };  // Codice: i file ci sono, la libreria va fatta o rifatta
// `mancanti`: l'elenco del codice che una partita non ha trovato (engine/runtime/core.cpp), che va aggiunto
Serve serve(const std::string &cartella, const std::string &mancanti);

enum class Fase { Fermo, Lettura, Traduzione, Compilazione, Unione, Fatto, Errore };
struct Vista {
    Fase fase = Fase::Fermo;
    float avanzamento = 0;  // di tutta la preparazione, 0-1
    std::string errore;     // da mostrare
};

// Una alla volta. `dump` vuoto: solo il codice, dai file già letti. Quelli di prima restano finché i nuovi non ci sono.
void avvia(const std::string &dump, const std::string &cartella, const std::string &mancanti);
bool in_corso();
Vista aggiorna();  // da chiamare a ogni fotogramma
void annulla();
std::string registro();  // il file con tutto quello che hanno scritto i due processi

}  // namespace preparazione
