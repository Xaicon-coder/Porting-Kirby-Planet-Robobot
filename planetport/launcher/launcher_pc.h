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

// I file del gioco mancano: li chiede e li estrae dal dump in `cartella` (runtime/setup.h). Vero quando ci sono,
// falso se il giocatore chiude la finestra.
bool prepara(const std::string &cartella);

// Le impostazioni (g_settings, salvate mentre cambiano). Vero: gioca. Falso: esci.
bool apri();

}  // namespace launcher_pc
