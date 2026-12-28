// PlanetPort's own achievements ("obiettivi"), for Kirby: Planet Robobot. The list is in goals_list.cpp, what the game
// is doing is read by goals_robobot.cpp, and this part keeps the earned ones (achievements.txt beside settings.ini, one
// file for both stories), shows a notice and tells RecompLauncher when it started the game (Recomp Achievements,
// third_party/recomp_achievements). Without it, everything works the same on this computer alone.
#pragma once
#include <SDL3/SDL.h>

#include <ctime>
#include <string>
#include <vector>

namespace goals {

// On RecompLauncher PROGRESS and WIN make the game "Beaten", and all but BONUS make it "Mastered"
enum Kind { EXTRA, PROGRESS, WIN, BONUS };

struct Goal {
    int id;             // never reused or changed: RecompLauncher knows it by this and by the event
    const char *event;  // ...and achievements.txt by this
    const char *it, *en;
    const char *how_it, *how_en;
    int points;  // 5, 10, 25 or 50
    Kind kind;
    const char *icon;  // one of RecompLauncher's
};
extern const std::vector<Goal> kGoals;

bool available();                  // the game playing has goals
time_t earned(const Goal &g);      // when (0: not yet)
int earned_count();
void boot();                       // once, before the game starts
void frame();                      // once per VBlank, from the frontend's thread
void draw(SDL_Renderer *r);        // the notice, over everything
void reach(const char *event, bool earlier = false);  // earlier: the save already had it when it was loaded
void save_loaded();
int print_list();                  // the list in RecompLauncher's format, on the standard output

// goals_robobot.cpp: looks at the game and calls reach()
void look();
}  // namespace goals
