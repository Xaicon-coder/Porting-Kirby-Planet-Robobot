// The story modes (story.h).
#include "story.h"

#include <atomic>
#include <cstring>
#include <filesystem>

#include "cloud.h"
#include "kernel.h"
#include "loader.h"
#include "settings.h"

namespace story {
static std::atomic<Mode> mode{ORIGINAL};  // (the game's thread changes it)
static std::atomic<int> player_count{1};  // (set from the frontend's thread, read from the game's)

bool available() { return g_game.program_id == kPlanetRobobot; }

void boot() {
    mode = available() && g_settings.story == HARD ? HARD : ORIGINAL;
    if (const char *v = getenv("RECOMP_STORY")) {  // (any game: the tests' own program has a save folder to check too)
        if (!strcmp(v, "hard")) mode = HARD;
        else if (!strcmp(v, "original")) mode = ORIGINAL;
        else FATAL("RECOMP_STORY=%s: original or hard\n", v);
    }
    if (const char *v = getenv("RECOMP_STORY_PLAYERS")) set_players(atoi(v));  // (tests)
    if (mode == HARD) LOG("[story] hard story, with its own save\n");
    if (available() && (mode == HARD || g_settings.story_choice || getenv("RECOMP_STORY_TRACE"))) install_rules();
}

void change(int m) {
    if (m == mode) return;
    cloud_quit();  // (this story's save uploaded first, if it changed)
    const std::string before = kernel::save_root();
    mode = (Mode)m;
    g_settings.story = m;
    std::filesystem::create_directories(kernel::save_root());
    kernel::save_moved(before);
    cloud_boot();
    save_auto_backup();
    LOG("[story] now the %s story, with its own save\n", m == HARD ? "hard" : "original");
}

void look_at(int m) { mode = m == HARD ? HARD : ORIGINAL; }
Mode active() { return mode; }
const char *name(int m) { return m == HARD ? "Hard" : "Original"; }
std::string save_folder() { return mode == HARD ? "/story-hard" : ""; }

void set_players(int n) { player_count = n < 1 ? 1 : n; }
int players() { return player_count; }
}  // namespace story
