// Preparazione guidata: dal dump di chi gioca al gioco pronto, senza installare niente. Legge il dump
// (engine/runtime/setup.h), traduce il codice e lo compila (prepara.py) in una libreria accanto ai file del gioco.
// Tutto avviene su questo computer, in processi separati: la finestra resta viva e si può annullare.
#pragma once
#include <string>

namespace preparazione {

enum class Serve { Niente, Dump, Codice };  // Codice: i file ci sono, la libreria va fatta o rifatta
// `mancanti`: l'elenco del codice che una partita non ha trovato (engine/runtime/core.cpp), che va aggiunto
Serve serve(const std::string &cartella, const std::string &mancanti);

enum class Fase { Fermo, Attesa, Lettura, Traduzione, Compilazione, Unione, Fatto, Errore };
struct Vista {
    Fase fase = Fase::Fermo;
    float avanzamento = 0;  // di tutta la preparazione, 0-1
    std::string errore;     // da mostrare
    bool file_sbagliato = false;  // l'errore è nel file scelto: se ne può scegliere un altro
};

// Una alla volta, anche tra due programmi (la finestra e --prepare): chi arriva secondo aspetta, in Fase::Attesa, e se
// l'altro ha finito non rifà niente. `dump` vuoto: solo il codice, dai file già letti. Quelli di prima restano finché i nuovi non ci sono.
void avvia(const std::string &dump, const std::string &cartella, const std::string &mancanti);
bool in_corso();
Vista aggiorna();  // da chiamare a ogni fotogramma
void annulla();
std::string registro();  // il file con tutto quello che hanno scritto i due processi

// Per un altro launcher (recomplauncher.json, "prepare"): tutta la preparazione senza finestra e senza domande. Scrive a
// che punto è come lo vuole RecompLauncher e dà l'esito del programma. `dump` vuoto: rifà il codice dai file già letti.
int senza_finestra(const std::string &dump, const std::string &cartella, const std::string &mancanti);

}  // namespace preparazione
