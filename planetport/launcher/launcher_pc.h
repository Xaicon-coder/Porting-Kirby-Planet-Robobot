// Launcher di PlanetPort per computer: la finestra che si apre prima del gioco, dove si regola tutto.
// Su telefoni e tablet non c'è: lì bastano il menu in gioco e i comandi a schermo.
#pragma once
#include <string>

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

// Il testo nella lingua del sistema
const char *T(const char *it, const char *en);

}  // namespace launcher_pc
