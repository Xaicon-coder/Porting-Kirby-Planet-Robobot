#include "lang.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <cstring>

namespace lang {

bool italian() {
    static const bool it = [] {
        if (const char *l = getenv("PLANETPORT_LINGUA"); l && *l) return !strncmp(l, "it", 2);
        int n = 0;
        SDL_Locale **loc = SDL_GetPreferredLocales(&n);
        const bool r = loc && n > 0 && !strncmp(loc[0]->language, "it", 2);
        SDL_free(loc);
        return r;
    }();
    return it;
}

const char *T(const char *it, const char *en) { return italian() ? it : en; }

std::string date(const char *fmt, const tm &t) {
    static const char *const days[] = {"dom", "lun", "mar", "mer", "gio", "ven", "sab"};
    static const char *const months[] = {"gennaio", "febbraio", "marzo",     "aprile",  "maggio",   "giugno",
                                         "luglio",  "agosto",   "settembre", "ottobre", "novembre", "dicembre"};
    std::string f = fmt;
    if (italian() && t.tm_wday >= 0 && t.tm_wday < 7 && t.tm_mon >= 0 && t.tm_mon < 12) {
        auto put = [&f](const char *code, const std::string &name) {
            for (size_t i; (i = f.find(code)) != std::string::npos;) f.replace(i, 2, name);
        };
        put("%a", days[t.tm_wday]);
        put("%b", std::string(months[t.tm_mon]).substr(0, 3));
        put("%B", months[t.tm_mon]);
    }
    char b[128];
    strftime(b, sizeof b, f.c_str(), &t);
    return b;
}

}  // namespace lang
