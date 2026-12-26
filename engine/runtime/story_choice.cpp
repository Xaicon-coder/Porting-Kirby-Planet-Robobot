// The question "which story?" (story_choice.h).
#include "story_choice.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "lang.h"
#include "settings.h"
#include "story.h"
#include "text.h"

namespace story {
namespace {

enum State { IDLE, ASKING, LEAVING };  // LEAVING: chosen, fading out while the button that chose is let go
std::atomic<int> state{IDLE};
std::atomic<int> selected{ORIGINAL};
bool held;                  // (the frontend's thread)
Uint64 since;               // when the state began (the frontend's thread)
int seen = IDLE;            // the state last drawn
SDL_FRect cards[MODES];     // where they are, in window pixels
int stick;                  // the left stick's side, so that one push moves once
constexpr Uint64 kFade = 220;

using lang::T;

constexpr SDL_FColor rgb(unsigned c, float a = 1) {
    return {(c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, a};
}

void rounded(SDL_Renderer *ren, const SDL_FRect &r, float radius, SDL_FColor a, SDL_FColor b) {  // a above, b below
    constexpr int kArc = 8;
    std::vector<SDL_Vertex> v;
    std::vector<int> ix;
    auto colour = [&](float y) {
        const float t = std::clamp((y - r.y) / r.h, 0.0f, 1.0f);
        return SDL_FColor{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
    };
    v.push_back({{r.x + r.w / 2, r.y + r.h / 2}, colour(r.y + r.h / 2), {}});
    const SDL_FPoint centres[4] = {{r.x + r.w - radius, r.y + r.h - radius}, {r.x + radius, r.y + r.h - radius},
                                   {r.x + radius, r.y + radius}, {r.x + r.w - radius, r.y + radius}};
    for (int q = 0; q < 4; q++)
        for (int i = 0; i <= kArc; i++) {
            const float g = (q + (float)i / kArc) * (float)M_PI / 2;
            const SDL_FPoint p{centres[q].x + std::cos(g) * radius, centres[q].y + std::sin(g) * radius};
            v.push_back({p, colour(p.y), {}});
        }
    const int n = 4 * (kArc + 1);
    for (int i = 0; i < n; i++) ix.insert(ix.end(), {0, 1 + i, 1 + (i + 1) % n});
    SDL_RenderGeometry(ren, nullptr, v.data(), (int)v.size(), ix.data(), (int)ix.size());
}

const text::Texture &words(SDL_Renderer *ren, const std::string &s, float px, SDL_Color c, bool bold) {
    static std::map<std::string, text::Texture> cache;
    char key[48];
    snprintf(key, sizeof key, "|%.1f|%02x%02x%02x|%d", px, c.r, c.g, c.b, bold);
    auto it = cache.find(s + key);
    if (it != cache.end()) return it->second;
    if (cache.size() > 64) {  // (the window is being resized)
        for (auto &[k, t] : cache) SDL_DestroyTexture(t.tex);
        cache.clear();
    }
    return cache[s + key] = text::render(ren, s, px, c, bold);
}
void centred(SDL_Renderer *ren, const std::string &s, float px, SDL_Color c, bool bold, float x, float y, float alpha) {
    const text::Texture &t = words(ren, s, px, c, bold);
    if (!t.tex) return;
    SDL_SetTextureColorModFloat(t.tex, alpha, alpha, alpha);  // (premultiplied)
    SDL_SetTextureAlphaModFloat(t.tex, alpha);
    const SDL_FRect to{std::round(x - t.w / 2.0f), std::round(y), (float)t.w, (float)t.h};
    SDL_RenderTexture(ren, t.tex, nullptr, &to);
}
std::vector<std::string> lines(const std::string &s, float px, float width) {
    std::vector<std::string> out;
    std::string line;
    for (size_t at = 0; at < s.size();) {
        const size_t end = std::min(s.find(' ', at), s.size());
        const std::string word = s.substr(at, end - at), longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && text::width(longer, px, false) > width) {
            out.push_back(line);
            line = word;
        } else {
            line = longer;
        }
        at = end + 1;
    }
    if (!line.empty()) out.push_back(line);
    return out;
}

void choose() {
    int from = ASKING;
    state.compare_exchange_strong(from, LEAVING);
}
void pick(int m) {
    if (state != LEAVING) selected = std::clamp(m, 0, MODES - 1);
}
int card_at(float x, float y) {
    for (int i = 0; i < MODES; i++)
        if (x >= cards[i].x && y >= cards[i].y && x < cards[i].x + cards[i].w && y < cards[i].y + cards[i].h) return i;
    return -1;
}

}  // namespace

int ask(CPU *c, int preselected) {
    if (const char *v = getenv("RECOMP_STORY_CHOICE")) return strcmp(v, "hard") ? ORIGINAL : HARD;
    pick(preselected);
    state = ASKING;
    const CPU saved = *c;
    while (state != IDLE) {
        c->r[0] = 16'000'000, c->r[1] = 0;
        rt_svc(c, 0x0A);  // SleepThread: the game's other threads (its music) go on
        *c = saved;
    }
    return selected;
}

bool asking() { return state != IDLE; }
void choice_held(bool h) { held = h; }

bool choice_event(SDL_Window *win, const SDL_Event &ev) {
    if (state == IDLE) return false;
    const float d = SDL_GetWindowPixelDensity(win);
    switch (ev.type) {
    case SDL_EVENT_KEY_DOWN: {
        const int k = ev.key.scancode;
        if (k == SDL_SCANCODE_LEFT || k == g_settings.key[BIND_LEFT] || k == g_settings.key[BIND_PAD_LEFT]) pick(selected - 1);
        else if (k == SDL_SCANCODE_RIGHT || k == g_settings.key[BIND_RIGHT] || k == g_settings.key[BIND_PAD_RIGHT]) pick(selected + 1);
        else if ((k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_SPACE || k == g_settings.key[BIND_A]) && !ev.key.repeat) choose();
        else return false;  // (Esc opens the menu, F11 the full screen)
        return true;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        const int b = ev.gbutton.button;
        if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) pick(selected - 1);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) pick(selected + 1);
        else if (b == g_settings.pad[BIND_A] || b == SDL_GAMEPAD_BUTTON_START) choose();
        else return false;
        return true;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        if (ev.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTX) return false;
        const int side = ev.gaxis.value > 18000 ? 1 : ev.gaxis.value < -18000 ? -1 : std::abs(ev.gaxis.value) < 9000 ? 0 : stick;
        if (side && side != stick) pick(selected + side);
        stick = side;
        return true;
    }
    case SDL_EVENT_MOUSE_MOTION:
        if (ev.motion.windowID != SDL_GetWindowID(win)) return false;
        if (const int i = card_at(ev.motion.x * d, ev.motion.y * d); i >= 0 && state == ASKING) pick(i);
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (ev.button.windowID != SDL_GetWindowID(win)) return false;
        if (const int i = card_at(ev.button.x * d, ev.button.y * d); i >= 0 && state == ASKING) pick(i), choose();
        return true;
    case SDL_EVENT_FINGER_DOWN: {
        if (ev.tfinger.windowID != SDL_GetWindowID(win)) return false;
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(win, &w, &h);
        if (const int i = card_at(ev.tfinger.x * w, ev.tfinger.y * h); i >= 0 && state == ASKING) pick(i), choose();
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP: return true;
    }
    return false;
}

void choice_draw(SDL_Window *win, SDL_Renderer *ren) {
    const int now = state;
    if (now != seen) seen = now, since = SDL_GetTicks();
    if (now == IDLE) return;
    const float t = std::min((SDL_GetTicks() - since) / (float)kFade, 1.0f);
    const float alpha = now == ASKING ? t : 1 - t;
    if (now == LEAVING && t >= 1) {
        if (!held) state = IDLE;
        return;
    }

    int lw, lh, ow = 0, oh = 0;
    SDL_RendererLogicalPresentation mode;
    SDL_GetRenderLogicalPresentation(ren, &lw, &lh, &mode);
    SDL_SetRenderLogicalPresentation(ren, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
    const float W = (float)ow, H = (float)oh, k = std::clamp(std::min(W / 720, H / 420), 0.45f, 4.0f);
    // The game has faded to black by now: a night sky of our own, in the launcher's colours.
    const SDL_FColor sky = rgb(0x3A2478, 0.96f * alpha), ground = rgb(0x120A2E, 0.96f * alpha);
    const SDL_Vertex corners[4] = {{{0, 0}, sky, {}}, {{W, 0}, sky, {}}, {{W, H}, ground, {}}, {{0, H}, ground, {}}};
    const int halves[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(ren, nullptr, corners, 4, halves, 6);
    for (unsigned i = 0, seed = 7; i < 70; i++) {
        auto next = [&seed] { return (float)((seed = seed * 1103515245u + 12345u) >> 16 & 0x7fff) / 0x7fff; };
        const float x = next() * W, y = next() * H, size = (1 + 1.6f * next()) * k, phase = next() * 6.28f;
        const float glow = 0.3f + 0.25f * std::sin(SDL_GetTicks() / 900.0f + phase);
        SDL_SetRenderDrawColorFloat(ren, 1, 0.95f, 1, glow * alpha);
        const SDL_FRect star{x, y, size, size};
        SDL_RenderFillRect(ren, &star);
    }

    const SDL_Color white{255, 255, 255, 255}, soft{221, 214, 240, 255};
    const float w = 310 * k, h = 156 * k, gap = 24 * k, top = (H - h) / 2 + 8 * k;
    centred(ren, T("Quale storia vuoi giocare?", "Which story do you want to play?"), 28 * k, white, true, W / 2, top - 64 * k, alpha);
    const char *const names[MODES] = {T("Storia originale", "Original story"), T("Storia difficile", "Hard story")};
    const char *const notes[MODES] = {
        T("Il gioco com'è nato.", "The game as it was made."),
        T("Colpi doppi, cure dimezzate, nemici e boss più resistenti.",
          "Double damage, half healing, tougher enemies and bosses.")};
    const SDL_FColor above[MODES] = {rgb(0xFF8FB6, alpha), rgb(0x7B3FC4, alpha)}, below[MODES] = {rgb(0xE2467F, alpha), rgb(0x3A1677, alpha)};
    for (int i = 0; i < MODES; i++) {
        const bool on = i == selected;
        const float grow = on ? 5 * k : 0;
        SDL_FRect r{W / 2 + (i ? gap / 2 : -gap / 2 - w), top, w, h};
        cards[i] = r;
        r = {r.x - grow, r.y - grow, r.w + 2 * grow, r.h + 2 * grow};
        if (on) rounded(ren, {r.x - 4 * k, r.y - 4 * k, r.w + 8 * k, r.h + 8 * k}, 26 * k, rgb(0xFFFFFF, alpha), rgb(0xFFE27A, alpha));
        rounded(ren, r, 22 * k, above[i], below[i]);
        const float x = r.x + r.w / 2;
        centred(ren, names[i], 25 * k, white, true, x, r.y + 30 * k, alpha);
        float y = r.y + 78 * k;
        for (const auto &line : lines(notes[i], 16 * k, w - 44 * k)) {
            centred(ren, line, 16 * k, white, false, x, y, alpha);
            y += 22 * k;
        }
        if (!on) rounded(ren, r, 22 * k, rgb(0x140A30, 0.24f * alpha), rgb(0x140A30, 0.24f * alpha));
    }
    centred(ren, T("Ogni storia ha il suo salvataggio", "Each story has its own save"), 16 * k, soft, false, W / 2, top + h + 26 * k, alpha);
    SDL_SetRenderLogicalPresentation(ren, lw, lh, mode);
}

}  // namespace story
