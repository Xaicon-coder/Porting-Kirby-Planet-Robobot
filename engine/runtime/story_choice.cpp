// The question "which story?" (story_choice.h), drawn like the launcher's main page (planetport/launcher/scena.h).
#include "story_choice.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <string>

#include "lang.h"
#include "settings.h"
#include "story.h"
#include "text.h"
#include "../../planetport/launcher/scena.h"

namespace story {
namespace {

enum State { IDLE, ASKING, LEAVING };  // LEAVING: chosen, fading out while the button that chose is let go
std::atomic<int> state{IDLE};
std::atomic<int> selected{ORIGINAL};
bool held;                  // (the frontend's thread)
Uint64 opened, since;       // when the question came up and when the state began (the frontend's thread)
int seen = IDLE;            // the state last drawn
SDL_FRect cards[MODES];     // where they are, in window pixels
int stick;                  // the left stick's side, up or down, so that one push moves once
constexpr Uint64 kFade = 220;

using lang::T;

// ---- lettering, in the launcher's style: a dark outline round the letters
struct Ink {
    unsigned top, bottom, outline;
    float stroke, spacing;  // in units, and in font sizes
    bool bold;
};
constexpr Ink kTitle{0xFFFFFF, 0xFFFFFF, 0x08204A, 3.5f, 0.03f, true}, kChosen{0xFFFFFF, 0xC4F53C, 0x08204A, 4, 0.03f, true},
    kNote{0xFFFFFF, 0xFFFFFF, 0x08275E, 2, 0.02f, false}, kDark{0x08204A, 0x08204A, 0, 0, 0.03f, false};

struct Line {
    text::Texture image;
    float margin;
};
std::map<std::string, Line> written;
void forget_lines() {
    for (auto &[key, l] : written) SDL_DestroyTexture(l.image.tex);
    written.clear();
}
// x: where it starts, y: its middle (pixels); narrower letters beyond `most` (units)
void write(SDL_Renderer *ren, const std::string &s, float x, float y, float size, const Ink &ink, float k, float most) {
    char key[64];
    snprintf(key, sizeof key, "|%.1f|%.3f|%x", size, k, ink.bottom);
    auto it = written.find(s + key);
    if (it == written.end()) {
        if (written.size() > 40) forget_lines();  // (the window is being resized)
        auto c8 = [](unsigned c) { return SDL_Color{(Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255}; };
        scena::carattere(true);  // (the menu and the rest keep the system's)
        const float letters = (float)std::count_if(s.begin(), s.end(), [](char c) { return ((unsigned char)c >> 6) != 2; });
        const float width = text::width(s, size * k, ink.bold) + letters * size * k * ink.spacing;
        if (width > most * k) size *= most * k / width;
        const text::Style st{c8(ink.top), c8(ink.bottom), c8(ink.outline), ink.stroke * k, size * k * ink.spacing};
        it = written.emplace(s + key, Line{text::render_styled(ren, s, size * k, ink.bold, st), (float)text::styled_margin(st)}).first;
        scena::carattere(false);
    }
    const Line &l = it->second;
    if (!l.image.tex) return;
    const SDL_FRect to{std::round(x - l.margin), std::round(y - l.image.h / 2.0f), (float)l.image.w, (float)l.image.h};
    SDL_RenderTexture(ren, l.image.tex, nullptr, &to);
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
        if (k == SDL_SCANCODE_UP || k == g_settings.key[BIND_UP] || k == g_settings.key[BIND_PAD_UP]) pick(selected - 1);
        else if (k == SDL_SCANCODE_DOWN || k == g_settings.key[BIND_DOWN] || k == g_settings.key[BIND_PAD_DOWN]) pick(selected + 1);
        else if ((k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_SPACE || k == g_settings.key[BIND_A]) && !ev.key.repeat) choose();
        else return false;  // (Esc opens the menu, F11 the full screen)
        return true;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        const int b = ev.gbutton.button;
        if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) pick(selected - 1);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) pick(selected + 1);
        else if (b == g_settings.pad[BIND_A] || b == SDL_GAMEPAD_BUTTON_START) choose();
        else return false;
        return true;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        if (ev.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTY) return false;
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
    if (now != seen) {
        if (seen == IDLE) opened = SDL_GetTicks();
        if (now == IDLE) scena::libera(), forget_lines();
        seen = now, since = SDL_GetTicks();
    }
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
    // (units: the launcher's 1280 x 720; a tall window has the words across it and the gears behind them)
    const float W = (float)ow, H = (float)oh, k = std::max(0.35f, std::min(W / (W > 1.2f * H ? 1280 : 680), H / 720));
    const scena::Vista view{W, H, k, H / 2, g_settings.launcher_motion ? (SDL_GetTicks() - opened) / 1000.0f : 0};
    auto Y = [&](float y) { return H / 2 + (y - 360) * k; };
    scena::sfondo(ren, view);
    write(ren, T("Quale storia vuoi giocare?", "Which story do you want to play?"), 60 * k, Y(170), 34, kTitle, k, 590);
    const char *const names[MODES] = {T("Storia originale", "Original story"), T("Storia difficile", "Hard story")};
    const char *const about[MODES] = {T("Il gioco com'è nato", "The game as it was made"), T("Colpi doppi, cure dimezzate", "Double damage, half healing")};
    float y = 236;
    const int on = selected;
    for (int i = 0; i < MODES; i++) {
        const float tall = i == on ? 148 : 72;
        cards[i] = {38 * k, Y(y), 600 * k, tall * k};
        if (i == on) {
            scena::disegna(ren, scena::TARGA, view, 38 * k, Y(y + 4));
            scena::disegna(ren, scena::STELLA, view, 106 * k, Y(y + 70), 1, i == HARD ? SDL_FColor{0.94f, 0.2f, 0.33f, 1} : SDL_FColor{0.23f, 0.78f, 0.75f, 1});
            write(ren, names[i], 186 * k, Y(y + 48.5f), 42, kChosen, k, 330);
            write(ren, about[i], 186 * k, Y(y + 103), 19, kDark, k, 336);
        } else {
            write(ren, names[i], 94 * k, Y(y + 36), 36, kTitle, k, 500);
        }
        y += tall;
    }
    if (on == HARD) write(ren, T("Nemici e boss hanno più vita.", "Enemies and bosses have more health."), 60 * k, Y(504), 19, kNote, k, 580);
    write(ren, T("Ogni storia ha il suo salvataggio.", "Each story has its own save."), 60 * k, Y(on == HARD ? 532 : 504), 19, kNote, k, 580);
    // It comes out of the game's own black, and goes back to it.
    SDL_SetRenderDrawColorFloat(ren, 0, 0, 0, 1 - alpha);
    const SDL_FRect all{0, 0, W, H};
    SDL_RenderFillRect(ren, &all);
    SDL_SetRenderLogicalPresentation(ren, lw, lh, mode);
}

}  // namespace story
