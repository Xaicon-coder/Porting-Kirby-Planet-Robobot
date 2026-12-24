// Loads the game's code (gioco.h). Empty in a program that has its game linked in.
#ifdef RECOMP_CODICE_ESTERNO
#include "gioco.h"

#include <dlfcn.h>

#include <cmath>
#include <cstring>
#include <filesystem>

#include "platform.h"
#ifdef __ANDROID__
#include <SDL3/SDL_system.h>
#endif
#include "rt.h"

#include "modulo.h"

namespace gioco {

std::string libreria(const std::string &cartella) {
#if defined(__ANDROID__)
    // Android loads code only from the app's internal storage: ImportaActivity puts it there
    const char *interna = SDL_GetAndroidInternalStoragePath();
    return std::string(interna ? interna : cartella) + "/gioco.so";
#elif TARGET_OS_IOS
    // signed with the app, where iOS wants an app's libraries (planetport/telefono/telefono.py)
    return std::filesystem::path(platform::exe_path()).parent_path().string() + "/Frameworks/gioco.dylib";
#else
    return cartella + "/gioco" + platform::module_suffix();
#endif
}

bool carica(const std::string &file, std::string &errore) {
    void *h = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char *e = dlerror();
        errore = e ? e : file;
        return false;
    }
    static RtOspite o{};
    o.versione = RT_MODULO_VERSIONE;
    o.dimensione = sizeof o;
    o.mem = g_mem;
    o.ic = &rt_ic;
    o.dispatch_gen = &rt_dispatch_gen;
    o.preempt_flag = &rt_preempt_flag;
    o.dispatch = rt_dispatch;
    o.dispatch_ic = rt_dispatch_ic;
    o.svc = rt_svc;
    o.preempt = rt_preempt;
    o.undefined = rt_undefined;
    o.copia = std::memcpy;
    o.riempi = std::memset;
    o.rint_ = ::rint, o.ceil_ = ::ceil, o.floor_ = ::floor, o.trunc_ = ::trunc, o.sqrt_ = ::sqrt;
    o.sqrtf_ = ::sqrtf;
    const auto collega = (GiocoCollega)dlsym(h, "gioco_collega");
    const auto entries = (const GuestEntry *)dlsym(h, "guest_entries");
    const auto count = (const u32 *)dlsym(h, "guest_entry_count");
    if (!collega || !entries || !count || !collega(&o)) {
        errore = "made for another version of PlanetPort";
        return false;
    }
    set_game_code(entries, *count);
    const auto cros = (const GuestCro *)dlsym(h, "guest_cros");
    const auto cro_count = (const u32 *)dlsym(h, "guest_cro_count");
    if (cros && cro_count) set_game_cros(cros, *cro_count);
    const auto classes = (const GuestClass *)dlsym(h, "guest_classes");
    const auto class_count = (const u32 *)dlsym(h, "guest_class_count");
    if (classes && class_count) set_game_classes(classes, *class_count);
    return true;
}

}  // namespace gioco
#endif
