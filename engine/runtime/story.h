// The story modes: the game's own, and PlanetPort's hard one, which plays the same story with harsher rules and
// keeps a save of its own. The mode is chosen in the launcher or the menu, and holds for the whole run unless the game
// asks which story to play after its title (Settings::story_choice, story_choice.h).
#pragma once
#include <string>

#include "rt.h"

namespace story {
enum Mode { ORIGINAL, HARD, MODES };
constexpr u64 kPlanetRobobot = 0x0004000000183600;

bool available();              // the game playing has a hard story
void look_at(int mode);        // before boot(): whose save kernel::save_root() names (the launcher shows both)
void boot();                   // after settings_load(): this run's mode (RECOMP_STORY=original|hard wins)
void change(int mode);         // on the game's thread, nothing of its save being read or written: the other story's
                               // save from now on (the game must then read it again)
Mode active();                 // this run's mode (ORIGINAL before boot())
const char *name(int mode);    // for the menu
std::string save_folder();     // where this run's save is, under the game's folder: "" or "/story-hard"

// How many Kirbys play (1 unless a second player joined): the hard story gives enemies more health for each.
void set_players(int n);
int players();

// The hard story's rules (story_rules.cpp): hooks in the game's code, called by boot(). RECOMP_STORY_TRACE=1 also
// installs them in the original story, only to log what they would see.
void install_rules();
}  // namespace story
