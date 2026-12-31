// Per-game settings file and save backups (see settings.h).
#include "settings.h"

#include <sys/stat.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>

#include <SDL3/SDL.h>

#include "cloud.h"
#include "kernel.h"
#include "lang.h"
#include "loader.h"
#include "profile.h"
#include "story.h"

namespace fs = std::filesystem;

Settings g_settings;

Settings::Settings() {
    static const int keys[BIND_COUNT] = {
        SDL_SCANCODE_X, SDL_SCANCODE_Z, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_1,
        SDL_SCANCODE_2, SDL_SCANCODE_RETURN, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_J,
        SDL_SCANCODE_L, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT};
    static const int buttons[BIND_BUTTONS] = {
        SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
        SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, kBindLeftTrigger, kBindRightTrigger,
        SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
        SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT};
    std::copy(std::begin(keys), std::end(keys), key);
    std::copy(std::begin(buttons), std::end(buttons), pad);
}
static const char *const kBindNames[BIND_COUNT] = {"a", "b", "x", "y", "l", "r", "zl", "zr", "start", "select", "up", "down",
                                                  "left", "right", "stick_up", "stick_down", "stick_left", "stick_right"};

static std::string settings_path() { return kernel::config_root() + "/settings.ini"; }

void settings_load() {
    std::ifstream f(settings_path());
    std::map<std::string, std::string> kv;
    g_settings.mods_off.clear();
    for (std::string line; std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // a mod's folder may have = in its name: its value is what follows the last one
        size_t eq = line.rfind("mod.", 0) == 0 ? line.rfind('=') : line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        if (line.rfind("mod.", 0) == 0) {
            if (line.substr(eq + 1) == "0") g_settings.mods_off.push_back(line.substr(4, eq - 4));
        } else
            kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    auto num = [&](const char *k, auto &v) {
        auto it = kv.find(k);
        if (it != kv.end()) v = (std::remove_reference_t<decltype(v)>)strtoll(it->second.c_str(), nullptr, 10);
    };
    Settings &s = g_settings;
    num("scale", s.scale);
    num("fps", s.fps);
    num("vsync", s.vsync);
    num("low_delay", s.low_delay);
    num("msaa", s.msaa);
    num("aniso", s.aniso);
    num("layout", s.layout);
    num("fullscreen", s.fullscreen);
    num("split", s.split);
    num("fullscreen2", s.fullscreen2);
    auto geom = [&](const char *k, int *g) {
        auto it = kv.find(k);
        if (it != kv.end()) sscanf(it->second.c_str(), "%d,%d,%d,%d", &g[0], &g[1], &g[2], &g[3]);
    };
    geom("window", s.geom);
    geom("window2", s.geom2);
    num("speed", s.speed);
    num("volume", s.volume);
    num("show_fps", s.show_fps);
    num("aim_speed", s.aim_speed);
    num("clock_offset", s.clock_offset);
    num("auto_backup", s.auto_backup);
    num("forgive_unsaved", s.forgive_unsaved);
    num("pip", s.pip);
    num("pip_corner", s.pip_corner);
    num("pip_x", s.pip_x);
    num("pip_y", s.pip_y);
    num("pip_size", s.pip_size);
    num("auto_focus", s.auto_focus);
    num("hud", s.hud);
    num("texture_graphics", s.tex_filter);  // (a new key: the 3DS's by default, whatever "texture_upscaling" said)
    num("texture_packs", s.texture_packs);
    num("texture_size", s.texture_size);
    num("video_upscaling", s.video_upscaling);
    num("item_stacks", s.stack_items);  // (a new key: on by default, whatever "stack_items" said)
    num("free_camera", s.free_camera);
    num("camera_invert_y", s.camera_invert_y);
    num("goal_notices", s.goal_notices);
    num("story", s.story);
    num("story_choice", s.story_choice);
    s.story = std::clamp(s.story, 0, story::MODES - 1);
    num("deadzone", s.deadzone);
    num("motion", s.motion);
    num("launcher", s.launcher);
    num("launcher_sounds", s.launcher_sounds);
    num("launcher_motion", s.launcher_motion);
    num("new_graphics", s.new_graphics);
    num("updates", s.updates);
    for (int i = 0; i < BIND_COUNT; i++) num((std::string("key_") + kBindNames[i]).c_str(), s.key[i]);
    for (int i = 0; i < BIND_BUTTONS; i++) num((std::string("pad_") + kBindNames[i]).c_str(), s.pad[i]);
    for (int &k : s.key) k = k > 0 && k < SDL_SCANCODE_COUNT ? k : 0;
    for (int &b : s.pad)
        if (b != kBindLeftTrigger && b != kBindRightTrigger && (b < 0 || b >= SDL_GAMEPAD_BUTTON_COUNT)) b = -1;
    s.deadzone = std::clamp(s.deadzone, 0, 60);
    s.updates = std::clamp(s.updates, 0, 2);
    s.scale = std::clamp(s.scale, 0, 9);
    s.fps = s.fps > 60 ? 120 : 60;
    // up to 0.1.1 a press of Tab, or a click of the right stick, saved the two screens upside down: put right once, in a
    // file that the program wrote then
    if (s.layout == 5 && kv.count("item_stacks") && !kv.count("layout_kept")) s.layout = 0;
    s.layout = std::max(s.layout, 0);  // (the frontend clamps it to its layouts)
    s.speed = std::clamp(s.speed, 25, 400);
    s.volume = std::clamp(s.volume, 0, 100);
    s.aim_speed = std::clamp(s.aim_speed, 25, 400);
    s.pip = std::clamp(s.pip, 0, 2);
    s.pip_corner = std::clamp(s.pip_corner, 0, 3);
    s.pip_size = std::clamp(s.pip_size, 15, 80);
    s.hud = std::clamp(s.hud, 0, 2);
    settings_export();
}

void settings_export() {
    // the GPU backend reads these once at startup; an environment variable given at launch wins
    // (a restarted game inherits them: the mark tells them apart from the ones given at launch)
    auto own = [](const char *name) { return getenv(name) && !getenv((std::string(name) + "_SAVED").c_str()); };
    static const bool own_msaa = own("GPU_MSAA"), own_aniso = own("GPU_ANISO"), own_video = own("GPU_TF_VIDEO"), own_level = own("GPU_LEVEL");
    auto put = [](const char *name, const std::string &value) {
        setenv(name, value.c_str(), 1);
        setenv((std::string(name) + "_SAVED").c_str(), "1", 1);
    };
    if (!own_msaa) put("GPU_MSAA", std::to_string(g_settings.msaa));
    if (!own_aniso) put("GPU_ANISO", std::to_string(g_settings.aniso));
    if (!own_video) put("GPU_TF_VIDEO", g_settings.video_upscaling ? "1" : "0");
    if (!own_level) put("GPU_LEVEL", std::to_string(std::clamp(g_settings.new_graphics, 0, 5)));  // (0: off)
}

void settings_save() {
    const Settings &s = g_settings;
    std::ofstream f(settings_path());
    f << "# written by the in-game menu (F1)\n"
      << "scale=" << s.scale << "\nfps=" << s.fps << "\nvsync=" << s.vsync << "\nlow_delay=" << s.low_delay << "\nmsaa=" << s.msaa << "\naniso=" << s.aniso << "\nlayout=" << s.layout << "\nlayout_kept=1"
      << "\nfullscreen=" << s.fullscreen << "\nsplit=" << s.split << "\nfullscreen2=" << s.fullscreen2
      << "\nwindow=" << s.geom[0] << ',' << s.geom[1] << ',' << s.geom[2] << ',' << s.geom[3]
      << "\nwindow2=" << s.geom2[0] << ',' << s.geom2[1] << ',' << s.geom2[2] << ',' << s.geom2[3] << "\nspeed=" << s.speed << "\nvolume=" << s.volume
      << "\nshow_fps=" << s.show_fps << "\nclock_offset=" << s.clock_offset << "\nauto_backup=" << s.auto_backup
      << "\nforgive_unsaved=" << s.forgive_unsaved
      << "\npip=" << s.pip << "\npip_corner=" << s.pip_corner << "\npip_x=" << s.pip_x << "\npip_y=" << s.pip_y
      << "\npip_size=" << s.pip_size << "\nauto_focus=" << s.auto_focus << "\nhud=" << s.hud
      << "\ntexture_graphics=" << s.tex_filter << "\ntexture_packs=" << s.texture_packs << "\ntexture_size=" << s.texture_size << "\nvideo_upscaling=" << s.video_upscaling << "\nitem_stacks=" << s.stack_items << "\naim_speed=" << s.aim_speed
      << "\nfree_camera=" << s.free_camera << "\ncamera_invert_y=" << s.camera_invert_y
      << "\ndeadzone=" << s.deadzone << "\nmotion=" << s.motion << "\nlauncher=" << s.launcher << "\nlauncher_sounds=" << s.launcher_sounds
      << "\nlauncher_motion=" << s.launcher_motion << "\nnew_graphics=" << s.new_graphics << "\nupdates=" << s.updates
      << "\ngoal_notices=" << s.goal_notices << "\nstory=" << s.story << "\nstory_choice=" << s.story_choice << "\n";
    for (int i = 0; i < BIND_COUNT; i++) f << "key_" << kBindNames[i] << "=" << s.key[i] << "\n";
    for (int i = 0; i < BIND_BUTTONS; i++) f << "pad_" << kBindNames[i] << "=" << s.pad[i] << "\n";
    for (const std::string &m : s.mods_off) f << "mod." << m << "=0\n";
}

// ---- mods
std::string mods_folder() { return kernel::config_root() + "/mods"; }

std::vector<mods::Mod> mods_list() { return mods::scan(mods_folder(), g_game.program_id, g_settings.mods_off).mods; }

void mods_turn(const std::string &name, bool on) {
    auto &off = g_settings.mods_off;
    off.erase(std::remove(off.begin(), off.end(), name), off.end());
    if (!on) off.push_back(name);
    settings_save();
}

// ---- saves
static const char *kParts[] = {"savedata", "extdata"};

static u64 dir_bytes(const fs::path &p) {
    u64 n = 0;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(p, ec); it != fs::recursive_directory_iterator(); it.increment(ec))
        if (it->is_regular_file(ec)) n += it->file_size(ec);
    return n;
}

static std::string backups_dir() { return kernel::save_root() + "/backups"; }

bool save_exists() {
    std::error_code ec;
    return dir_bytes(kernel::save_root() + "/savedata") > 0 || fs::exists(kernel::save_root() + "/extdata", ec);
}

time_t save_written() {
    const fs::path p = kernel::save_root() + "/savedata";
    std::error_code ec;
    time_t newest = 0;
    for (auto it = fs::recursive_directory_iterator(p, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        struct stat st;
        if (it->is_regular_file(ec) && stat(it->path().string().c_str(), &st) == 0) newest = std::max(newest, st.st_mtime);
    }
    return newest;
}

std::string save_summary() {
    if (!save_exists()) return lang::T("Ancora nessuno", "No save yet");
    const time_t newest = save_written();
    u64 bytes = dir_bytes(kernel::save_root() + "/savedata") + dir_bytes(kernel::save_root() + "/extdata");
    const std::string when = newest ? lang::date(lang::T(", scritto il %d %b alle %H:%M", ", last written %d %b %H:%M"), *localtime(&newest)) : "";
    return std::to_string((bytes + 1023) / 1024) + " KB" + when;
}

std::vector<SaveBackup> save_backups() {
    std::vector<SaveBackup> v;
    std::error_code ec;
    for (auto &e : fs::directory_iterator(backups_dir(), ec))
        if (e.is_directory(ec)) v.push_back({e.path().filename().string(), e.path().string(), dir_bytes(e.path())});
    std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return a.name > b.name; });
    return v;
}

bool save_backup_now(const std::string &suffix) {
    if (!save_exists()) return false;
    char ts[64];
    time_t now = time(nullptr);
    strftime(ts, sizeof ts, "%Y-%m-%d %H.%M.%S", localtime(&now));
    fs::path dst = fs::path(backups_dir()) / (std::string(ts) + suffix);
    std::error_code ec;
    fs::create_directories(dst, ec);
    for (const char *part : kParts) {
        fs::path src = fs::path(kernel::save_root()) / part;
        if (fs::exists(src, ec)) fs::copy(src, dst / part, fs::copy_options::recursive, ec);
        if (ec) {
            LOG("[saves] backup failed: %s\n", ec.message().c_str());
            return false;
        }
    }
    LOG("[saves] backed up to %s\n", dst.string().c_str());
    return true;
}

static bool remove_current() {
    std::error_code ec;
    for (const char *part : kParts) fs::remove_all(fs::path(kernel::save_root()) / part, ec);
    return !ec;
}

bool save_restore(const SaveBackup &b) {
    save_backup_now(" before restore");
    if (!remove_current()) return false;
    std::error_code ec;
    for (const char *part : kParts) {
        fs::path src = fs::path(b.path) / part;
        if (fs::exists(src, ec)) fs::copy(src, fs::path(kernel::save_root()) / part, fs::copy_options::recursive, ec);
    }
    LOG("[saves] restored %s%s\n", b.name.c_str(), ec ? (" (error: " + ec.message() + ")").c_str() : "");
    if (!ec) cloud_restored();
    return !ec;
}

bool save_delete_current() {
    save_backup_now(" before delete");
    LOG("[saves] deleted the current save (a copy is in backups/)\n");
    if (!remove_current()) return false;
    cloud_deleted();
    return true;
}

bool save_delete_backup(const SaveBackup &b) {
    std::error_code ec;
    fs::remove_all(b.path, ec);
    return !ec;
}

void save_auto_backup() {
    if (!g_settings.auto_backup || !save_backup_now(" auto")) return;
    int kept = 0;
    for (auto &b : save_backups())
        if (b.name.size() > 5 && b.name.compare(b.name.size() - 5, 5, " auto") == 0 && ++kept > 5)
            save_delete_backup(b);
}

// ---- a session that ended without a save: the game finds its own mark still set and scolds the player for it
// (Animal Crossing's Resetti). What the game last wrote is kept; only the mark goes.
static u32 crc32c(const u8 *p, size_t n) {
    static u32 table[256];
    if (!table[1])
        for (u32 i = 0; i < 256; i++) {
            u32 c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? (c >> 1) ^ 0x82F63B78 : c >> 1;  // (the Castagnoli polynomial)
            table[i] = c;
        }
    u32 c = 0xffffffff;
    while (n--) c = table[(c ^ *p++) & 0xff] ^ (c >> 8);
    return ~c;
}

void save_forgive_unsaved() {
    if (!g_settings.forgive_unsaved) return;
    std::map<std::string, std::vector<const profile::UnsavedMark *>> by_file;
    for (const auto &m : profile::unsaved_marks()) by_file[m.file].push_back(&m);
    for (const auto &[name, marks] : by_file) {
        const std::string path = kernel::save_root() + "/savedata/" + name;
        std::ifstream in(path, std::ios::binary);
        std::vector<u8> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        bool changed = false;
        for (const profile::UnsavedMark *m : marks) {
            if ((u64)m->block + 4 + m->size > d.size() || !(d[m->offset] & m->bits)) continue;
            u32 stored;
            memcpy(&stored, &d[m->block], 4);
            if (stored != crc32c(&d[m->block + 4], m->size)) {
                LOG("[save] %s: the block at %x does not match its CRC; its unsaved mark is left\n", name.c_str(), m->block);
                continue;
            }
            d[m->offset] &= (u8)~m->bits;
            const u32 crc = crc32c(&d[m->block + 4], m->size);
            memcpy(&d[m->block], &crc, 4);
            changed = true;
            LOG("[save] %s: the last session ended without a save; cleared its mark at %x\n", name.c_str(), m->offset);
        }
        if (!changed) continue;
        const std::string tmp = path + ".tmp";  // (written whole, then put in place)
        std::ofstream out(tmp, std::ios::binary);
        out.write((const char *)d.data(), (std::streamsize)d.size());
        out.close();
        std::error_code ec;
        if (out) fs::rename(tmp, path, ec);
        if (!out || ec) {
            fs::remove(tmp, ec);
            LOG("[save] could not write %s\n", path.c_str());
        }
    }
}
