// Launcher di PlanetPort per computer: la finestra che si apre prima del gioco, dove si regola tutto.
// Su telefoni e tablet non c'è: lì bastano il menu in gioco e i comandi a schermo.
#pragma once
#include <SDL3/SDL.h>

#include <functional>
#include <string>
#include <vector>

#include "lang.h"

namespace launcher_pc {

// Se aprire il launcher per questo avvio. No con --play, nelle prove automatiche (variabili RECOMP_ di prova, video
// finto), quando il gioco si riavvia da solo e se il giocatore l'ha disattivato (attivo: g_settings.launcher);
// --launcher lo apre comunque.
bool richiesto(int argc, char **argv);
bool forzato(int argc, char **argv);

// Il gioco va preparato (planetport/prepara): chiede il dump, se serve, e mostra l'avanzamento finché il gioco è pronto
// in `cartella`. Vero quando lo è, falso se il giocatore chiude la finestra.
bool prepara(const std::string &cartella, const std::string &mancanti);

// Le impostazioni (g_settings, salvate mentre cambiano). Vero: gioca. Falso: esci.
bool apri();

// Le stesse righe del launcher per il menu durante la partita (runtime/menu.cpp), che le disegna a modo suo. Cambiano
// g_settings; metterle in pratica tocca al menu. `riavvio`: quello che cambia vale dal prossimo avvio.
struct Voce {
    std::string nome, valore, nota;
    std::function<void(int)> cambia;  // -1 o +1
    std::function<void()> attiva;
    bool titolo = false, riavvio = false;
};
enum Pagina { PAGINA_GRAFICA, PAGINA_SCHERMI, PAGINA_COMANDI, PAGINA_MOD };
std::vector<Voce> voci(Pagina p, SDL_Window *finestra);

// Un comando aspetta il suo tasto (la riga che lo assegna è stata scelta): gli eventi passano prima da qui. Vero se
// l'evento era per lui.
bool assegna_evento(const SDL_Event &ev);
bool assegna_in_corso();  // (dopo 8 secondi smette di aspettare)
void annulla_assegna();

// Il nome di un tasto del primo controller collegato, com'è scritto sul controller (SDL_GamepadButton)
std::string nome_del_bottone(int b);

// Il testo nella lingua del sistema
using lang::T;

}  // namespace launcher_pc
