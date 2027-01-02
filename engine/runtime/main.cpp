// Entry point: loads the game files, boots the HLE kernel and runs the host frontend.
#include <unistd.h>

#include "cloud.h"
#include "frontend.h"
#include "goals.h"
#ifdef PLANETPORT_SENZA_GIOCO
#include "gioco.h"
#endif
#include "gpu_iface.h"
#include "kernel.h"
#include "kirby2.h"
#include "loader.h"
#include "service.h"
#include "settings.h"
#include "story.h"

#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <sys/stat.h>

#include "platform.h"
#if HOST_MOBILE
#include <SDL3/SDL_main.h>  // the system owns the process: SDL starts the app and calls main() from it
#endif

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "launcher.h"
#ifdef PLANETPORT_LAUNCHER
#include "../../planetport/filmati/filmati_hd.h"
#include "../../planetport/launcher/aggiorna.h"
#include "../../planetport/launcher/launcher_pc.h"
#include "../../planetport/prepara/prepara.h"
#endif
#if !defined(__APPLE__) && !defined(__ANDROID__)
#include "setup.h"
#endif

std::string g_save_base = "save";
std::string g_source_dir;  // (rt.h)
char **g_argv;  // for restarting the game from the menu
std::string g_start_game;  // (multi-game app) the game playing, which a restart goes straight back to

#ifdef RECOMP_MODULES
// A multi-game app: games/<name>/ holds each game's files and <name>.dylib (.so) its code. The player picks one from the
// list, the last one played selected (RECOMP_START_GAME=<name> skips the list: restarts, tests).
static std::string choose_game(const std::filesystem::path &games_dir, const std::filesystem::path &code_dir) {
    std::vector<LauncherGame> games;
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator(games_dir, ec)) {
        if (!std::filesystem::exists(e.path() / "exheader.bin")) continue;
        LauncherGame g{e.path().filename().string(), e.path().string()};
        g.name = smdh_title(g.dir + "/exefs/icon.bin");
        if (g.name.empty()) g.name = g.id;
        g.icon = smdh_icon(g.dir + "/exefs/icon.bin");
        games.push_back(std::move(g));
    }
    if (games.empty()) FATAL("no games in %s\n", games_dir.string().c_str());
    std::sort(games.begin(), games.end(), [](const auto &a, const auto &b) { return a.name < b.name; });
    const std::string last_file = g_save_base + "/last_game.txt";
    std::string want;
    const char *start = getenv("RECOMP_START_GAME");
    if (start) want = start;
    else std::getline(std::ifstream(last_file) >> std::ws, want);
    auto it = std::find_if(games.begin(), games.end(), [&](const auto &g) { return g.id == want; });
    const int found = it == games.end() ? -1 : (int)(it - games.begin());
    const int i = start && found >= 0 ? found : games.size() == 1 ? 0 : launcher_choose(games, std::max(found, 0));
    std::filesystem::create_directories(g_save_base, ec);
    std::ofstream(last_file) << games[i].id << "\n";
    const std::string lib = (code_dir / (games[i].id + platform::module_suffix())).string();
    void *h = dlopen(lib.c_str(), RTLD_NOW);
    if (!h) FATAL("cannot load %s: %s\n", lib.c_str(), dlerror());
    const auto entries = (const GuestEntry *)dlsym(h, "guest_entries");
    const auto count = (const u32 *)dlsym(h, "guest_entry_count");
    if (!entries || !count) FATAL("%s has no game code\n", lib.c_str());
    set_game_code(entries, *count);
    const auto cros = (const GuestCro *)dlsym(h, "guest_cros");  // (games with CRO modules)
    const auto cro_count = (const u32 *)dlsym(h, "guest_cro_count");
    if (cros && cro_count) set_game_cros(cros, *cro_count);
    const auto classes = (const GuestClass *)dlsym(h, "guest_classes");
    const auto class_count = (const u32 *)dlsym(h, "guest_class_count");
    if (classes && class_count) set_game_classes(classes, *class_count);
    g_start_game = games[i].id;
    return games[i].dir;
}
#endif

// In an app bundle nobody sees stderr: show fatal errors in a dialog that says where the log is.
static void fatal_dialog(const char *msg) {
    std::string text = std::string(msg) + "\nLog: " + kernel::config_root() + "/log.txt";
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, g_game.title.c_str(), text.c_str(), nullptr);
}

int main(int argc, char **argv) {
    g_argv = argv;
#if defined(__ANDROID__)
    platform::android_start();
#elif TARGET_OS_IOS
    // a folder that can be written, for what the tests ask for (RECOMP_SHOT, ...)
    if (const char *home = getenv("HOME")) (void)chdir((std::string(home) + "/tmp").c_str());
#endif
    if (argc > 1 && std::string(argv[1]) == "--emit-shaders") return gpu::emit_shaders(argc - 2, argv + 2);
    if (argc > 1 && std::string(argv[1]) == "--achievements") return goals::print_list();
#if !defined(__APPLE__) && !defined(__ANDROID__)
    // the game files from the player's own dump (runtime/setup.h), for the Windows packages that ship none
    if (argc > 1 && std::string(argv[1]) == "--setup") return setup::run(argc - 2, argv + 2);
#endif
#ifdef PLANETPORT_LAUNCHER
    if (argc > 1 && std::string(argv[1]) == "--cerca-aggiornamenti") return aggiorna::da_riga_di_comando(false);
    if (argc > 1 && std::string(argv[1]) == "--aggiorna") return aggiorna::da_riga_di_comando(true);
#endif
    std::string dir = "data/" RECOMP_GAME;
    bool bundle = false;
    // inside an app bundle: game files in Contents/Resources/game (macOS), game/ next to the executable (iOS) or
    // resources/game next to it (tools/bundle_linux.sh) (games/<name>/ for a multi-game app, with the code in
    // Frameworks/, or lib/ on Linux), saves in platform::app_data_dir() (the app's own container on iOS)
    if (const std::string exe = platform::exe_path(); !exe.empty()) {
        const auto exe_dir = std::filesystem::path(exe).parent_path();
        const auto res = HOST_MOBILE ? exe_dir : TARGET_OS_OSX ? exe_dir.parent_path() / "Resources" : exe_dir / "resources";
        const std::string app_support = platform::app_data_dir();
#ifdef RECOMP_MODULES
        if (std::filesystem::exists(res / "games")) {
            bundle = true;
            g_save_base = app_support;
            dir = choose_game(res / "games", HOST_MOBILE    ? exe_dir / "Frameworks"
                                             : TARGET_OS_OSX ? exe_dir.parent_path() / "Frameworks"
                                                             : exe_dir / "lib");
        } else {
            dir = choose_game(exe_dir / "games", exe_dir);  // a build folder (games/<name>: links to data/<name>)
        }
#else
        if (std::filesystem::exists(res / "game" / "exheader.bin")) {
            dir = (res / "game").string();
            bundle = true;
            g_save_base = app_support;
        }
#endif
#ifdef RECOMP_SOURCE_REL
        // a build folder's executable: the source tree from where it is, for the per-game files a build folder doesn't
        // have (games/<title id>/, system_archives/); a package has those with it, and holds no build machine path
        std::error_code src_ec;
        if (!bundle && !std::filesystem::is_directory(res / "game", src_ec) && !std::filesystem::is_directory(res / "games", src_ec)) {
            std::string s = (exe_dir / RECOMP_SOURCE_REL).lexically_normal().generic_string();
            while (s.size() > 1 && s.back() == '/') s.pop_back();
            g_source_dir = s;
        }
#endif
    }
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "-v") g_verbose = 1;
        else if (a == "-vv") g_verbose = 2;
        // --save-dir=<folder>: the saves and settings somewhere else (a launcher keeps each game's in its own
        // folder; the packaged default is the app data folder)
        else if (a.rfind("--save-dir=", 0) == 0) g_save_base = a.substr(11);
        else if (a == "--launcher" || a == "--play" || a == "--prepare" || a.rfind("--game=", 0) == 0) continue;  // (planetport/launcher)
        else dir = a;
    }
    if (const char *v = getenv("RECOMP_VERBOSE")) g_verbose = atoi(v);
#if defined(PLANETPORT_LAUNCHER) && !defined(RECOMP_MODULES)
    const bool launcher = launcher_pc::richiesto(argc, argv);
#ifndef __APPLE__  // (runtime/setup.cpp is not in Mac builds)
    {
        // a package's first start, or its first after an update that changes how the game is made: the game goes where
        // the next start finds it (resources/game)
        namespace fs = std::filesystem;
        const std::string game = (fs::path(platform::exe_path()).parent_path() / "resources" / "game").string();
        const std::string missing = g_save_base + "/missing_functions.txt";
        // --prepare [--game=<dump>]: the same setup without a window, for another launcher (recomplauncher.json)
        std::string dump;
        bool prepare = false;
        for (int i = 1; i < argc; i++) {
            const std::string a = argv[i];
            if (a == "--prepare") prepare = true;
            else if (a.rfind("--game=", 0) == 0) dump = a.substr(7);
        }
        if (prepare) return preparazione::senza_finestra(dump, game, missing);
#ifdef PLANETPORT_SENZA_GIOCO
        const auto needed = preparazione::serve(bundle ? dir : game, missing);
#else
        const auto needed = fs::exists(fs::path(dir) / "exheader.bin") ? preparazione::Serve::Niente : preparazione::Serve::Dump;
#endif
        auto say = [](const std::string &text) {
            fprintf(stderr, "%s\n", text.c_str());
            const char *video = getenv("SDL_VIDEO_DRIVER");  // (a test without a screen has nobody to press OK)
            if (!video || (strcmp(video, "dummy") && strcmp(video, "offscreen")))
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "PlanetPort", text.c_str(), nullptr);
        };
        if (needed != preparazione::Serve::Niente && platform::other_launcher()) {
            // without a file of "done" that launcher runs --prepare again by itself: if this start does not get to the
            // end (closed half way), the next Play there completes the game
            std::error_code ec;
            fs::remove(fs::path(game) / "gioco.txt", ec);
            if (needed == preparazione::Serve::Dump) {  // (only that launcher can ask it which file)
                say(launcher_pc::T(
                    "Manca la copia del gioco. In RecompLauncher, nella pagina del gioco, scegli di nuovo il file della tua copia di Kirby: Planet Robobot, poi premi Gioca.",
                    "Your copy of the game is missing. In RecompLauncher, on the game's page, choose the file of your copy of Kirby: Planet Robobot again, then press Play."));
                return 1;
            }
        }
        // only the code to be made (an update, a setup stopped half way): done here, with its progress, and the game starts
        if (needed != preparazione::Serve::Niente && (launcher || platform::other_launcher())) {
            if (!launcher_pc::prepara(game, missing)) return 0;
            if (preparazione::serve(game, missing) != preparazione::Serve::Niente) {  // (never a round of restarts)
                say(std::string(launcher_pc::T("La preparazione è finita ma il gioco risulta ancora incompleto. Registro: ",
                                               "The setup ended but the game is still incomplete. Log: ")) + preparazione::registro());
                return 1;
            }
            execv(platform::exe_path().c_str(), argv);
            FATAL("cannot restart: %s\n", strerror(errno));
        }
    }
#endif
#endif
    mem::init();
#ifdef PLANETPORT_SENZA_GIOCO
    if (std::string why; !gioco::carica(gioco::libreria(dir), why)) {
        g_fatal_hook = fatal_dialog;
        if (HOST_MOBILE)
            FATAL("This app does not contain the game, or it was made for another version of PlanetPort: prepare it again "
                  "on your computer (%s)\n", why.c_str());
        FATAL("cannot load the game (%s): start PlanetPort without --play to set it up\n", why.c_str());
    }
#endif
    load_game(dir);
    std::filesystem::create_directories(kernel::config_root());
    rt_log_open(kernel::config_root() + "/log.txt");
#ifdef PLANETPORT_LAUNCHER
    platform::report_crashes(kernel::config_root(), aggiorna::versione_attuale());
#else
    platform::report_crashes(kernel::config_root(), "");
#endif
    if (getenv("PLANETPORT_PROVA_CHIUSURA")) {  // (planetport/prova_launcher.py)
        static int *volatile nowhere;
        *nowhere = 1;
    }
    if (bundle) g_fatal_hook = fatal_dialog;
    settings_load();
#if defined(PLANETPORT_LAUNCHER) && !defined(RECOMP_MODULES)
    if (launcher && (g_settings.launcher || launcher_pc::forzato(argc, argv))) {
        if (!launcher_pc::apri()) return 0;
        settings_export();
    }
#endif
    story::boot();  // (before anything touches the save: each story has its own)
    std::filesystem::create_directories(kernel::save_root());
#ifdef PLANETPORT_LAUNCHER
    if (g_settings.video_upscaling) {  // the player's own Full HD copies of the game's videos, if there are any
        const char *f = getenv("PLANETPORT_FILMATI");
        filmati::apri(f ? f : g_game.dir + "/filmati-hd");
        if (filmati::pronti()) gpu::g_hd_video = filmati::fotogramma;
    }
#endif
    cloud_boot();  // (a newer save from another device: runtime/cloud.cpp)
    save_auto_backup();
    kernel::init_services();
    frontend_init();
    kirby2::init();
    goals::boot();
    save_forgive_unsaved();  // (after the backup, with the profile loaded, before the game reads its save)
    kernel::BootInfo bi{g_game.text_addr, g_game.stack_size, g_game.priority, g_game.program_id};
    kernel::start(bi);
    frontend_run();
    return 0;
}
