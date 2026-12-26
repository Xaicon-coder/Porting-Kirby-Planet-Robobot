// PlanetPort per il secondo giocatore: si collega alla partita di un amico, ne mostra le immagini e manda i comandi.
// Non contiene il gioco e non ne ha bisogno.
//
//     planetport-player2 [codice d'invito]
//
// Senza codice lo prende dagli appunti. Tab: solo lo schermo superiore. F11: schermo intero.
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "partita.h"
#include "lang.h"

namespace {
SDL_Window *finestra;
SDL_Renderer *ren;
SDL_Gamepad *pad;
SDL_AudioStream *altoparlante;

// Gli stessi tasti del gioco (engine/runtime/frontend.cpp).
rete::Comandi leggi_comandi() {
    rete::Comandi c;
    const bool *k = SDL_GetKeyboardState(nullptr);
    static const struct { SDL_Scancode t; uint32_t b; } tasti[] = {
        {SDL_SCANCODE_X, 1 << 0}, {SDL_SCANCODE_Z, 1 << 1}, {SDL_SCANCODE_BACKSPACE, 1 << 2}, {SDL_SCANCODE_RETURN, 1 << 3},
        {SDL_SCANCODE_L, 1 << 4}, {SDL_SCANCODE_J, 1 << 5}, {SDL_SCANCODE_I, 1 << 6}, {SDL_SCANCODE_K, 1 << 7},
        {SDL_SCANCODE_W, 1 << 8}, {SDL_SCANCODE_Q, 1 << 9}, {SDL_SCANCODE_S, 1 << 10}, {SDL_SCANCODE_A, 1 << 11}};
    for (auto &t : tasti)
        if (k[t.t]) c.tasti |= t.b;
    c.cx = (int16_t)((k[SDL_SCANCODE_RIGHT] - k[SDL_SCANCODE_LEFT]) * 155);
    c.cy = (int16_t)((k[SDL_SCANCODE_UP] - k[SDL_SCANCODE_DOWN]) * 155);
    if (pad) {
        static const struct { SDL_GamepadButton t; uint32_t b; } bottoni[] = {
            {SDL_GAMEPAD_BUTTON_EAST, 1 << 0}, {SDL_GAMEPAD_BUTTON_SOUTH, 1 << 1}, {SDL_GAMEPAD_BUTTON_BACK, 1 << 2},
            {SDL_GAMEPAD_BUTTON_START, 1 << 3}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1 << 4},
            {SDL_GAMEPAD_BUTTON_DPAD_LEFT, 1 << 5}, {SDL_GAMEPAD_BUTTON_DPAD_UP, 1 << 6},
            {SDL_GAMEPAD_BUTTON_DPAD_DOWN, 1 << 7}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 1 << 8},
            {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 1 << 9}, {SDL_GAMEPAD_BUTTON_NORTH, 1 << 10},
            {SDL_GAMEPAD_BUTTON_WEST, 1 << 11}};
        for (auto &b : bottoni)
            if (SDL_GetGamepadButton(pad, b.t)) c.tasti |= b.b;
        const int x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
        if (std::abs(x) > 4000 || std::abs(y) > 4000) {
            c.cx = (int16_t)(x * 156 / 32767);
            c.cy = (int16_t)(-y * 156 / 32767);
        }
    }
    return c;
}

void prendi_pad() {
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    pad = n > 0 ? SDL_OpenGamepad(ids[0]) : nullptr;
    SDL_free(ids);
}

// Tiene pronti circa 50 ms di suono: abbastanza da non sentire i ritardi della rete, non tanto da notarli.
void suona(const int16_t *pcm, size_t n) {
    if (!altoparlante) return;
    static bool avviato = false;
    static double media = 0;
    constexpr int kPronti = 48000 * 50 / 1000;
    int coda = SDL_GetAudioStreamQueued(altoparlante) / 4;
    if (avviato && coda == 0) {
        SDL_PauseAudioStreamDevice(altoparlante);
        avviato = false;
    }
    if (coda > kPronti * 4) return;
    SDL_PutAudioStreamData(altoparlante, pcm, (int)(n * 4));
    coda += (int)n;
    if (!avviato && coda >= kPronti) {
        media = coda;
        SDL_ResumeAudioStreamDevice(altoparlante);
        avviato = true;
    }
    // I due computer non hanno lo stesso orologio: la velocità si corregge di poco, senza che si senta.
    media += (coda - media) * 0.02;
    SDL_SetAudioStreamFrequencyRatio(altoparlante, 1.0f + std::clamp((float)((media - kPronti) / kPronti * 0.02), -0.01f, 0.01f));
}

void scritta(float y, const std::string &s, float scala) {
    int w, h;
    SDL_GetCurrentRenderOutputSize(ren, &w, &h);
    const float largo = 8.0f * (float)s.size();
    scala = std::min(scala, std::max(1.0f, std::floor((float)w * 0.95f / std::max(largo, 1.0f))));
    SDL_SetRenderScale(ren, scala, scala);
    SDL_RenderDebugText(ren, ((float)w / scala - largo) / 2, y * (float)h / scala, s.c_str());
    SDL_SetRenderScale(ren, 1, 1);
}

SDL_FRect dentro(const SDL_FRect &area, float w, float h) {
    const float s = std::min(area.w / w, area.h / h);
    return {area.x + (area.w - w * s) / 2, area.y + (area.h - h * s) / 2, w * s, h * s};
}

std::string appunti() {
    char *t = SDL_GetClipboardText();
    std::string s = t ? t : "";
    SDL_free(t);
    return s;
}
}  // namespace

int main(int argc, char **argv) {
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");  // (su Windows può bloccare l'avvio per mezzo minuto)
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    if (!SDL_CreateWindowAndRenderer("PlanetPort - Player 2", 1280, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &finestra, &ren)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(ren, 1);
    if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        const SDL_AudioSpec a{SDL_AUDIO_S16, 2, 48000};
        altoparlante = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &a, nullptr, nullptr);
    }
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, rete::kLarghezza, rete::kAltezza);
    prendi_pad();

    rete::Invitato partita;
    partita.su_audio = suona;
    bool immagine = false, solo_sopra = false, fuori = false;
    if (argc > 1) partita.entra(argv[1]);
    // Per le prove: dopo N secondi salva la finestra ed esce; tasti tenuti premuti (i bit del 3DS).
    const char *tasti_prova = getenv("PLANETPORT_PROVA_TASTI");
    const char *prova = getenv("PLANETPORT_PROVA_SECONDI");
    const Uint64 fine = prova ? SDL_GetTicks() + (Uint64)atoi(prova) * 1000 : 0;
    Uint64 prossimo = SDL_GetTicksNS();
    while (!fuori) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) fuori = true;
            if (e.type == SDL_EVENT_GAMEPAD_ADDED && !pad) pad = SDL_OpenGamepad(e.gdevice.which);
            if (e.type == SDL_EVENT_GAMEPAD_REMOVED && pad && SDL_GetGamepadID(pad) == e.gdevice.which) {
                SDL_CloseGamepad(pad);
                prendi_pad();
            }
            const rete::Fase f = partita.stato().fase;
            const bool ferma = f == rete::Fase::CHIUSA || f == rete::Fase::ERRORE;
            const bool via = (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_V)) ||
                             (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_START);
            if (ferma && via) partita.entra(appunti());
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                if (e.key.scancode == SDL_SCANCODE_TAB) solo_sopra = !solo_sopra;
                if (e.key.scancode == SDL_SCANCODE_F11) SDL_SetWindowFullscreen(finestra, !(SDL_GetWindowFlags(finestra) & SDL_WINDOW_FULLSCREEN));
                if (e.key.scancode == SDL_SCANCODE_ESCAPE) {
                    if (ferma) fuori = true;
                    else partita.esci();
                }
            }
        }
        const rete::Stato s = partita.stato();
        const bool collegati = s.fase == rete::Fase::COLLEGATI;
        // I comandi seguono l'orologio del gioco, non quello dello schermo (che può essere a 144 Hz).
        const Uint64 ora = SDL_GetTicksNS();
        if (ora >= prossimo) {
            prossimo = std::max(prossimo + 16715000, ora - 16715000);
            if (collegati) {
                rete::Comandi c = leggi_comandi();
                if (tasti_prova) c.tasti |= (uint32_t)strtoul(tasti_prova, nullptr, 16);
                partita.comandi(c);
            }
        }
        if (partita.immagine([&](const uint8_t *const p[3], const int q[3]) {
                SDL_UpdateYUVTexture(tex, nullptr, p[0], q[0], p[1], q[1], p[2], q[2]);
            }))
            immagine = true;
        if (!collegati) immagine = false;

        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        int w, h;
        SDL_GetCurrentRenderOutputSize(ren, &w, &h);
        if (immagine) {
            const SDL_FRect sopra{0, 0, rete::kLarghezza, rete::kAltezzaSopra},
                sotto{1, rete::kAltezzaSopra + 2, rete::kLarghezzaSotto - 2, rete::kAltezzaSotto - 3};  // (senza i bordi, dove i colori si mescolano)
            const float quota = solo_sopra ? 1.0f : 0.75f;
            const SDL_FRect a = dentro({0, 0, (float)w * quota, (float)h}, 400, 240);
            SDL_RenderTexture(ren, tex, &sopra, &a);
            if (!solo_sopra) {
                const SDL_FRect b = dentro({(float)w * quota, 0, (float)w * (1 - quota), (float)h}, 320, 240);
                SDL_RenderTexture(ren, tex, &sotto, &b);
            }
        } else {
            SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
            scritta(0.3f, "PlanetPort - Player 2", 4);
            if (collegati) scritta(0.5f, lang::T("Collegato: aspetto l'immagine...", "Connected: waiting for the picture..."), 2);
            else if (s.fase == rete::Fase::IN_ATTESA) scritta(0.5f, lang::T("Mi collego...", "Connecting..."), 2);
            else scritta(0.5f, lang::T("Copia l'invito, poi premi Invio o Start", "Copy the invite code, then press Enter or Start"), 2);
            scritta(0.6f, s.messaggio, 2);
        }
        if (fine && SDL_GetTicks() >= fine) {
            if (SDL_Surface *f = SDL_RenderReadPixels(ren, nullptr)) {
                SDL_SaveBMP(f, "secondo.bmp");
                SDL_DestroySurface(f);
            }
            printf("fase %d, immagini %llu, ritardo %d ms, %d kbit/s %s\n", (int)s.fase, (unsigned long long)s.immagini,
                   s.ritardo_ms, s.kbit, s.messaggio.c_str());
            fuori = true;
        }
        SDL_RenderPresent(ren);
        if (SDL_GetTicksNS() - ora < 1000000) SDL_DelayNS(2000000);  // (senza sincronia verticale)
    }
    partita.esci();
    SDL_Quit();
    return 0;
}
