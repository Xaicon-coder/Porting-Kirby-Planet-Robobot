#include "prepare.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "gpu_iface.h"
#include "kernel.h"
#include "lang.h"
#include "platform.h"
#include "rt.h"
#include "text.h"

namespace prepare {
namespace {
void centred(SDL_Renderer *r, const std::string &s, float px, bool bold, SDL_Color c, float cx, float y) {
    const text::Texture t = text::render(r, s, px, c, bold);
    if (!t.tex) return;
    const SDL_FRect d{cx - t.w / 2.0f, y, (float)t.w, (float)t.h};
    SDL_RenderTexture(r, t.tex, nullptr, &d);
    SDL_DestroyTexture(t.tex);
}
void draw(SDL_Renderer *r, u32 done, u32 total) {
    int w = 0, h = 0;
    SDL_GetCurrentRenderOutputSize(r, &w, &h);
    const float u = std::max(1.0f, std::min(w / 640.0f, h / 360.0f));
    SDL_SetRenderDrawColor(r, 14, 16, 28, 255);
    SDL_RenderClear(r);
    centred(r, lang::T("Preparazione della grafica", "Preparing graphics"), 24 * u, true, {255, 255, 255, 255}, w / 2.0f,
            h / 2.0f - 56 * u);
    const SDL_FRect back{w / 2.0f - 180 * u, h / 2.0f - 6 * u, 360 * u, 12 * u};
    SDL_SetRenderDrawColor(r, 52, 58, 84, 255);
    SDL_RenderFillRect(r, &back);
    const SDL_FRect bar{back.x, back.y, back.w * (total ? (float)done / total : 1.0f), back.h};
    SDL_SetRenderDrawColor(r, 255, 132, 176, 255);
    SDL_RenderFillRect(r, &bar);
    char n[48];
    snprintf(n, sizeof n, "%u / %u", done, total);
    centred(r, n, 14 * u, false, {170, 176, 200, 255}, w / 2.0f, h / 2.0f + 16 * u);
    centred(r, HOST_MOBILE ? lang::T("Tocca per saltare", "Tap to skip")
                           : lang::T("Premi un tasto per saltare", "Press any key or button to skip"),
            14 * u, false, {170, 176, 200, 255}, w / 2.0f, h / 2.0f + 46 * u);
    // for tests: the screen as a picture (the last one drawn stays)
    if (const char *path = getenv("PLANETPORT_PREPARE_SHOT"))
        if (SDL_Surface *p = SDL_RenderReadPixels(r, nullptr)) {
            SDL_SaveBMP(p, path);
            SDL_DestroySurface(p);
        }
    SDL_RenderPresent(r);
}
}  // namespace

void run(SDL_Window *window, SDL_Renderer *r, void (*quit)()) {
    if (kernel::deterministic() || getenv("GPU_SYNC_SHADERS") || getenv("PLANETPORT_NO_PREPARE")) return;
    u32 done = 0, total = 0;
    gpu::prepare_progress(&done, &total);
    if (done >= total) return;
    const u64 start = SDL_GetTicks();
    // never longer than this: a slow PC gets to its game, the rest goes on under it
    const char *max = getenv("PLANETPORT_PREPARE_MAX");  // (seconds, for tests)
    const u64 limit = (max ? (u64)atoi(max) : 60) * 1000;
    const u32 first = done;
    u64 moved = start;
    u32 last = done;
    bool shown = false, skipped = false;
    std::vector<SDL_Event> later;  // what the game's loop must still see (a controller plugged in, ...)
    // for tests: PLANETPORT_PREPARE_SHOW=1 shows the screen whatever is left; =skip also presses a key on it
    const char *test = getenv("PLANETPORT_PREPARE_SHOW");
    int lw = 0, lh = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    while (done < total && !skipped) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT || (ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && ev.window.windowID == SDL_GetWindowID(window)))
                quit();
            else if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                     ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_FINGER_DOWN)
                skipped |= shown && !(ev.type == SDL_EVENT_KEY_DOWN && ev.key.repeat);
            else if (ev.type != SDL_EVENT_KEY_UP && ev.type != SDL_EVENT_GAMEPAD_BUTTON_UP && ev.type != SDL_EVENT_MOUSE_BUTTON_UP &&
                     ev.type != SDL_EVENT_FINGER_UP && ev.type != SDL_EVENT_MOUSE_MOTION && ev.type != SDL_EVENT_FINGER_MOTION)
                later.push_back(ev);
        }
        const u64 now = SDL_GetTicks();
        gpu::prepare_progress(&done, &total);
        if (done != last) last = done, moved = now;
        if (now - moved > 15000 || now - start >= limit) break;  // (stuck or slow: the game starts anyway)
        if (!shown && (test || now - start >= 400)) {
            // about a second of work or less at the rate so far: no screen
            if (!test && done > first && (double)(total - done) * (now - start) / (done - first) <= 1000) break;
            SDL_GetRenderLogicalPresentation(r, &lw, &lh, &mode);
            SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
            shown = true;
        }
        if (shown) draw(r, done, total);
        if (shown && test && std::string(test) == "skip") {
            SDL_Event key{};
            key.type = SDL_EVENT_KEY_DOWN;
            key.key.scancode = SDL_SCANCODE_SPACE;
            SDL_PushEvent(&key);
        }
        if (done < total) SDL_Delay(16);
    }
    if (shown) SDL_SetRenderLogicalPresentation(r, lw, lh, mode);
    for (SDL_Event &e : later) SDL_PushEvent(&e);
    gpu::prepare_end();
    LOG("prepare: %u of %u shaders ready after %.1f s%s\n", done, total, (SDL_GetTicks() - start) / 1000.0,
        skipped ? " (skipped)" : shown ? "" : " (no screen)");
}
}  // namespace prepare
