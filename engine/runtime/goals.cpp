// The achievements' store, notice and link to RecompLauncher (goals.h).
#include "goals.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

#include "kernel.h"
#include "lang.h"
#include "loader.h"
#include "settings.h"
#include "story.h"
#include "text.h"
#ifdef PLANETPORT_RECOMP_ACHIEVEMENTS
#include "rl_achievements.h"
#endif

namespace goals {
namespace {

using lang::T;

// ---- the earned ones
std::map<std::string, time_t> store;
bool store_read;

std::string store_path() { return kernel::config_root() + "/achievements.txt"; }

void read_store() {
    if (store_read) return;
    store_read = true;
    std::ifstream f(store_path());
    for (std::string line; std::getline(f, line);) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        const long long t = strtoll(line.c_str() + eq + 1, nullptr, 10);
        store[line.substr(0, eq)] = t > 0 ? (time_t)t : 1;  // (lines of goals this version does not know are kept)
    }
}

void write_store() {  // beside it first: closing the game half way never loses the old one
    const std::string path = store_path(), fresh = path + ".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        f << "# PlanetPort's achievements: name=when\n";
        for (const auto &[event, when] : store) f << event << "=" << (long long)when << "\n";
        if (!f.flush()) {
            LOG("[goals] cannot write %s\n", fresh.c_str());
            return;
        }
    }
    std::error_code ec;
    std::filesystem::rename(fresh, path, ec);
    if (ec) LOG("[goals] cannot replace %s: %s\n", path.c_str(), ec.message().c_str());
}

// ---- the notices, one at a time
struct Notice {
    std::string title, line;
};
std::vector<Notice> notices;
u64 shown_since;
constexpr u64 kNotice = 270, kSlide = 13;  // (VBlanks, 60 a second)

// Those a loaded save already had come one after the other: one notice for all of them.
int from_save;
u64 from_save_at;

void notify(const Notice &n) {
    if (g_settings.goal_notices) notices.push_back(n);
}

const Goal *find(const char *event) {
    for (const Goal &g : kGoals)
        if (!strcmp(g.event, event)) return &g;
    return nullptr;
}

// PLANETPORT_PROVA_OBIETTIVI="60:event,90:-event" reaches goals at those frames, in any game (a minus: from a save)
struct Scripted {
    u64 frame;
    std::string event;
};
std::vector<Scripted> scripted;
const char *script() { return getenv("PLANETPORT_PROVA_OBIETTIVI"); }

bool launcher_shows_them() {
#ifdef PLANETPORT_RECOMP_ACHIEVEMENTS
    return rl_ach_quiet_toasts();
#else
    return false;
#endif
}

void box(SDL_Renderer *r, float x, float y, float w, float h, Uint32 c) {
    const SDL_FRect f{x, y, w, h};
    SDL_SetRenderDrawColor(r, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255);
    SDL_RenderFillRect(r, &f);
}

void star(SDL_Renderer *r, float x, float y, float radius) {
    const SDL_FColor c{1, 0.85f, 0.2f, 1};
    SDL_Vertex v[11] = {{{x, y}, c, {}}};
    int idx[30];
    for (int i = 0; i < 10; i++) {
        const float a = (float)i * 0.6283185f - 1.5707963f, d = i % 2 ? radius * 0.52f : radius;
        v[i + 1] = {{x + std::cos(a) * d, y + std::sin(a) * d}, c, {}};
        idx[i * 3] = 0, idx[i * 3 + 1] = i + 1, idx[i * 3 + 2] = (i + 1) % 10 + 1;
    }
    SDL_RenderGeometry(r, nullptr, v, 11, idx, 30);
}

struct Lines {
    std::string of;
    float px = 0;
    text::Texture title, line;
} lines;

}  // namespace

bool available() { return g_game.program_id == story::kPlanetRobobot || script(); }

time_t earned(const Goal &g) {
    read_store();
    const auto it = store.find(g.event);
    return it == store.end() ? 0 : it->second;
}

int earned_count() {
    return (int)std::count_if(kGoals.begin(), kGoals.end(), [](const Goal &g) { return earned(g) != 0; });
}

void boot() {
    if (!available()) return;
    read_store();
    if (const char *s = script())
        for (std::string all = s; !all.empty();) {
            const size_t e = all.find(',');
            const std::string one = all.substr(0, e);
            all = e == std::string::npos ? "" : all.substr(e + 1);
            const size_t c = one.find(':');
            if (c != std::string::npos) scripted.push_back({strtoull(one.c_str(), nullptr, 10), one.substr(c + 1)});
        }
#ifdef PLANETPORT_RECOMP_ACHIEVEMENTS
#ifdef PLANETPORT_VERSION
    rl_ach_set_info("", PLANETPORT_VERSION);
#endif
    if (rl_ach_init("", nullptr, nullptr)) LOG("[goals] connected to RecompLauncher\n");
    // what was earned before, perhaps without it: kept there too, never as Ranked
    for (const Goal &g : kGoals)
        if (earned(g)) rl_ach_event_earlier(g.event);
#endif
}

void reach(const char *event, bool earlier) {
    const Goal *g = find(event);
    if (!g) {
        LOG("[goals] unknown: %s\n", event);
        return;
    }
#ifdef PLANETPORT_RECOMP_ACHIEVEMENTS
    // (told again even if it is not new here: RecompLauncher counts a live one for more than one from a save)
    if (earlier) rl_ach_event_earlier(event);
    else rl_ach_event(event);
#endif
    if (earned(*g)) return;
    store[event] = time(nullptr);
    write_store();
    LOG("[goals] %s%s\n", event, earlier ? " (already in the save)" : "");
    if (earlier) from_save++, from_save_at = g_frame;
    else notify({T(g->it, g->en), T(g->how_it, g->how_en)});
}

void save_loaded() {
#ifdef PLANETPORT_RECOMP_ACHIEVEMENTS
    rl_ach_save_loaded();
#endif
}

void frame() {
    if (!available()) return;
    for (const Scripted &s : scripted)
        if (s.frame == g_frame) {
            const bool earlier = s.event[0] == '-';
            if (earlier) save_loaded();
            reach(s.event.c_str() + earlier, earlier);
        }
    if (g_game.program_id == story::kPlanetRobobot || getenv("PLANETPORT_PROVA_SALVATAGGIO")) look();
#ifdef PLANETPORT_RECOMP_ACHIEVEMENTS
    static bool slow_told;
    if (g_settings.speed < 100 && !slow_told) rl_ach_casual("slow_motion"), slow_told = true;
    rl_ach_frame();
#endif
}

void draw(SDL_Renderer *r) {
    const u64 now = g_frame;
    if (from_save && now - from_save_at > 30) {
        const std::string n = std::to_string(from_save);
        notify({T("Obiettivi già raggiunti: ", "Achievements already earned: ") + n, T("Li aveva il tuo salvataggio.", "Your save had them.")});
        from_save = 0;
    }
    if (notices.empty()) return;
    if (launcher_shows_them()) return notices.clear();
    if (!shown_since) shown_since = now;
    const u64 t = now - shown_since;
    if (t >= kNotice) {
        notices.erase(notices.begin());
        shown_since = 0;
        return;
    }
    int lw, lh, ow, oh;
    SDL_RendererLogicalPresentation mode;
    SDL_GetRenderLogicalPresentation(r, &lw, &lh, &mode);
    SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_GetCurrentRenderOutputSize(r, &ow, &oh);
    const Notice &n = notices.front();
    float k = std::clamp((float)std::min(ow / 640.0f, oh / 480.0f), 0.8f, 3.0f);
    const float around = 74;  // (the star's side and the margins)
    for (const float widest = std::max(text::width(n.title, 19, true), text::width(n.line, 14, false)) + around; widest * k > ow * 0.94f && k > 0.4f;) k *= 0.9f;
    if (lines.of != n.title + "\n" + n.line || lines.px != k) {
        SDL_DestroyTexture(lines.title.tex);
        SDL_DestroyTexture(lines.line.tex);
        lines = {n.title + "\n" + n.line, k, text::render(r, n.title, 19 * k, {255, 255, 255, 255}, true),
                 text::render(r, n.line, 14 * k, {0xA9, 0xDC, 0xFF, 255}, false)};
    }
    const float w = std::max(lines.title.w, lines.line.w) + around * k, h = 58 * k;
    // down from the top edge, and back up
    const float in = std::min({1.0f, (float)t / kSlide, (float)(kNotice - t) / kSlide});
    const float x = std::floor((ow - w) / 2), y = std::floor(-h + (h + 12 * k) * in * (2 - in));
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    box(r, x - 3 * k, y - 3 * k, w + 6 * k, h + 6 * k, 0x08204A);
    box(r, x, y, w, h, 0x1D4FB8);
    box(r, x, y, 6 * k, h, 0xFF8A00);
    star(r, x + 34 * k, y + h / 2, 18 * k);
    const SDL_FRect a{x + 62 * k, y + 7 * k, (float)lines.title.w, (float)lines.title.h}, b{x + 62 * k, y + 32 * k, (float)lines.line.w, (float)lines.line.h};
    if (lines.title.tex) SDL_RenderTexture(r, lines.title.tex, nullptr, &a);
    if (lines.line.tex) SDL_RenderTexture(r, lines.line.tex, nullptr, &b);
    SDL_SetRenderLogicalPresentation(r, lw, lh, mode);
}

int print_list() {
    printf("{\n  \"format\": 1,\n  \"game\": \"planetport\",\n  \"source\": \"events\",\n  \"achievements\": [\n");
    for (const Goal &g : kGoals)  // (no title or description holds a quote or a backslash: planetport/prova_obiettivi.py)
        printf("    {\"id\": %d, \"title\": \"%s\", \"description\": \"%s\", \"points\": %d, %s\"icon\": \"%s\", \"event\": \"%s\"}%s\n", g.id, g.en,
               g.how_en, g.points, g.kind == PROGRESS ? "\"type\": \"progression\", " : g.kind == WIN ? "\"type\": \"win\", " : g.kind == BONUS ? "\"bonus\": true, " : "", g.icon,
               g.event, &g == &kGoals.back() ? "" : ",");
    printf("  ]\n}\n");
    return 0;
}

}  // namespace goals
