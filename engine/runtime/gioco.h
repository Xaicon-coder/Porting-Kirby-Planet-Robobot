// The game's code as a library made on the player's device (runtime/modulo.h), for a program that holds no game.
#pragma once
#include <string>

namespace gioco {
std::string libreria(const std::string &cartella);  // the library in a game folder: gioco.dll, gioco.so or gioco.dylib
// Loads it and gives its tables to the runtime. After mem::init(). False, with the reason, if it can't.
bool carica(const std::string &file, std::string &errore);
}  // namespace gioco
