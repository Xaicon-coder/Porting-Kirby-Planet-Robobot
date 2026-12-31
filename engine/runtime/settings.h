// Per-game user settings (<save dir>/<title id>/settings.ini), changed from the in-game menu (runtime/menu.mm).
// Environment variables given at launch (GPU_MSAA, GPU_ANISO, ...) take precedence over the file.
#pragma once
#include <ctime>
#include <string>
#include <vector>

#include "mods.h"
#include "platform.h"

#include "rt.h"

// What the player can rebind: the 3DS's buttons, then the circle pad's directions (keyboard only: gamepads use the
// left stick)
enum Bind { BIND_A, BIND_B, BIND_X, BIND_Y, BIND_L, BIND_R, BIND_ZL, BIND_ZR, BIND_START, BIND_SELECT, BIND_UP, BIND_DOWN,
            BIND_LEFT, BIND_RIGHT, BIND_BUTTONS, BIND_PAD_UP = BIND_BUTTONS, BIND_PAD_DOWN, BIND_PAD_LEFT, BIND_PAD_RIGHT, BIND_COUNT };
constexpr int kBindLeftTrigger = 100, kBindRightTrigger = 101;  // (in Settings::pad, beside SDL_GamepadButton's values)

struct Settings {
    int scale = 0;          // internal resolution: 0 auto (from the window), 1-9 (up to gpu::max_scale)
    int fps = 60;           // 120: a picture in between the game's own ones, on displays fast enough for it
    bool vsync = true;      // presents wait for the display's refresh
    int new_graphics = 0;   // the new engine, a test on Robobot's 1-1: 0 off, 1 very low to 5 ultra (GPU_LEVEL; applies at launch)
    bool low_delay = false; // the controls' delay before all: no vsync, no pictures in between, each one shown once ready
    int msaa = 4;           // samples per pixel: 1 (off), 2, 4, 8 (applies at launch)
    int aniso = 16;         // max anisotropy: 1 (off), 2, 4, 8, 16 (applies at launch)
    int layout = HOST_MOBILE ? 6 : 0;  // the layout table in frontend.cpp (0 stacked, 1 top screen only, ... 6 touch)
    bool fullscreen = false;
    bool split = false;        // separate windows: the top screen in the main one, the bottom screen in a second
    bool fullscreen2 = false;  // the bottom screen's window
    int geom[4] = {}, geom2[4] = {};  // window positions and sizes (x, y, w, h; w 0: not saved yet)
    int speed = 100;        // game speed in percent of the 3DS's (VBlank and audio clocks)
    int volume = 100;       // percent
    bool show_fps = false;  // frame rate counter in the corner
    int aim_speed = 100;    // percent: aiming with the right stick and the mouse (games with an "aim" profile)
    s64 clock_offset = 0;   // seconds added to the Mac's clock for the 3DS clock
    bool auto_backup = true;  // copy the save into backups/ at each launch (the last 5 are kept)
    bool forgive_unsaved = true;  // clear the profile's "unsaved" marks at launch (no scolding after a crash)
    // single-screen layouts
    int pip = 1;              // the other screen in a corner: 0 off, 1 while it changes, 2 always
    int pip_corner = 0;       // 0 top right, 1 top left, 2 bottom right, 3 bottom left
    int pip_x = -1, pip_y = -1;  // where it was dragged: its top left in thousandths of the window (-1: the corner)
    int pip_size = 38;        // its height in percent of the window's
    bool auto_focus = true;   // the game's profile picks the screen (e.g. the bottom one on world maps)
    int hud = 1;              // the profile's HUD over the top screen: 0 off, 1 when the bottom screen is hidden, 2 always
    // how the game's textures look (gpu::texture_filter_name): 0 as on the 3DS, 3 redrawn by the image network (what
    // the backend has instead, where it cannot); 1 and 2, plain filters, are not in the menus
    int tex_filter = 0;
    bool texture_packs = false;   // the pictures of an emulator's texture pack, if the player has put one in textures/
    int texture_size = 4;         // how much larger the network draws them: 2 (Full HD) or 4 (4K)
    bool video_upscaling = true;  // ...of videos too, with a gentler filter (Vulkan)
    bool stack_items = true;   // stacks in the pockets, for games whose profile has them (runtime/stacks.cpp)
    bool free_camera = true;       // the right stick turns the camera, for games whose profile has it (freecam.cpp)
    int key[BIND_COUNT];       // SDL_Scancode (0: none)
    int pad[BIND_BUTTONS];     // SDL_GamepadButton or kBind...Trigger (-1: none)
    int deadzone = 12;         // percent of the left stick's travel that does nothing
    bool motion = true;        // the gyroscope of the gamepad or of the phone moves the 3DS's (runtime/motion.h)
    bool launcher = true;      // the launcher opens before the game (planetport/launcher)
    bool launcher_sounds = true;
    bool launcher_motion = true;  // its background moves
    int updates = 0;           // at launch: 0 nothing, 1 look for a new version, 2 install it too
    std::vector<std::string> mods_off;  // the mods turned off, "mod.<name>=0" (mods.h; applies at launch)
    Settings();                // (the default binds)
    bool camera_invert_y = false;  // ...pushed up, it looks down
    bool goal_notices = true;      // achievements show a notice (goals.h)
    bool story_choice = false;     // the game asks which story after its title (story_choice.h; applies at launch)
    int story = 0;                 // story::Mode, for games with a hard story (applies at launch)
};

// The one choice the menus show, "Textures": 0 the game's own, 1 Full HD, 2 4K (the network's 2x and 4x), 3 the
// player's pack (what it does not have is drawn at 4K)
inline int texture_choice(const Settings &s) { return s.texture_packs ? 3 : !s.tex_filter ? 0 : s.texture_size == 2 ? 1 : 2; }
inline void set_texture_choice(Settings &s, int c) {
    s.tex_filter = c ? 3 : 0;
    s.texture_size = c == 1 ? 2 : 4;
    s.texture_packs = c == 3;
}
// The same in a menu, where the pack can be chosen only if there is one: without, a pack chosen before shows as the 4K
// it is drawn as, and is back with its files
inline int shown_texture_choice(const Settings &s, bool pack) { return texture_choice(s) == 3 && !pack ? 2 : texture_choice(s); }
inline void turn_texture_choice(Settings &s, int d, bool pack) {
    const int n = pack ? 4 : 3;
    set_texture_choice(s, (shown_texture_choice(s, pack) + d + n) % n);
}

extern Settings g_settings;

void settings_load();  // also exports the launch-time settings to the GPU backend's environment variables
void settings_save();
void settings_export();  // the launch-time settings again, after a change before the GPU backend starts

// The player's mods (mods.h), for the launcher: what is in their folder, whether each is on, and its warnings. A change
// applies when the game next starts.
std::string mods_folder();                              // <save dir>/<title id>/mods (it may not exist yet)
std::vector<mods::Mod> mods_list();                     // in alphabetical order
void mods_turn(const std::string &name, bool on);       // and saves the settings

// Save management (the menu's Saves page): the game's save data is <save root>/savedata and extdata/.
struct SaveBackup {
    std::string name, path;  // name: "2026-10-27 19.42.03" (+ " auto" / " before restore" / " before delete")
    u64 bytes;
};
std::vector<SaveBackup> save_backups();  // newest first
bool save_exists();
time_t save_written();                    // when the game last wrote it (0: never)
std::string save_summary();               // "18 KB, written 27 Oct 19:04" or "no save yet"
bool save_backup_now(const std::string &suffix = "");
bool save_restore(const SaveBackup &b);   // backs up the current save first; the game must be restarted
bool save_delete_current();               // backs it up first; the game must be restarted
bool save_delete_backup(const SaveBackup &b);
void save_auto_backup();                  // at launch, if enabled
void save_forgive_unsaved();              // at launch, if enabled: clears the profile's "unsaved" marks
