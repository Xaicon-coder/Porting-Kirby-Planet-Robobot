// The story modes: the game's own, and PlanetPort's hard one, which plays the same story with harsher rules and
// keeps a save of its own. The mode is chosen in the menu and holds for the whole run (a change needs a restart: the
// game reads its save at boot).
#pragma once
#include <string>

#include "rt.h"

namespace story {
enum Mode { ORIGINAL, HARD, MODES };
constexpr u64 kPlanetRobobot = 0x0004000000183600;

bool available();              // the game playing has a hard story
void boot();                   // after settings_load(): fixes this run's mode (RECOMP_STORY=original|hard wins)
Mode active();                 // this run's mode (ORIGINAL before boot())
const char *name(int mode);    // for the menu
std::string save_folder();     // where this run's save is, under the game's folder: "" or "/story-hard"

// How many Kirbys play (1 unless a second player joined): the hard story gives enemies more health for each.
void set_players(int n);
int players();
}  // namespace story
