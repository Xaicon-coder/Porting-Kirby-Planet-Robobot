// I suoni del launcher (vedi suoni.h).
#include "suoni.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>

#include "settings.h"

namespace suoni {
namespace {

constexpr int kFreq = 48000;
struct Nota {
    float hz, dura, forza;
    int quando, i = 0;  // campioni: quanto manca, e quanti ne ha già suonati
};
std::mutex mx;
std::vector<Nota> note;
SDL_AudioStream *uscita;

void SDLCALL riempi(void *, SDL_AudioStream *s, int servono, int) {
    float b[512];
    while (servono > 0) {
        const int n = std::min(512, servono / (int)sizeof(float) + 1);
        std::fill(b, b + n, 0.0f);
        {
            std::lock_guard l(mx);
            for (Nota &q : note)
                for (int j = 0; j < n; j++) {
                    if (q.quando > 0) {
                        q.quando--;
                        continue;
                    }
                    const float t = (float)q.i++ / kFreq;
                    if (t > q.dura) continue;
                    // una campanella: la nota e la sua ottava, con un attacco di 4 ms
                    const float spegne = std::exp(-5 * t / q.dura) * std::min(1.0f, t * 250), a = 2 * (float)M_PI * q.hz * t;
                    b[j] += q.forza * spegne * (std::sin(a) + 0.35f * std::sin(2 * a) * std::exp(-9 * t / q.dura));
                }
            std::erase_if(note, [](const Nota &q) { return q.quando <= 0 && (float)q.i / kFreq > q.dura; });
        }
        SDL_PutAudioStreamData(s, b, n * (int)sizeof(float));
        servono -= n * (int)sizeof(float);
    }
}

}  // namespace

void apri() {
    if (uscita || !SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
    const SDL_AudioSpec come{SDL_AUDIO_F32, 1, kFreq};
    uscita = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &come, riempi, nullptr);
    if (uscita) SDL_ResumeAudioStreamDevice(uscita);
    else SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void chiudi() {
    if (!uscita) return;
    for (int i = 0; i < 50; i++) {
        {
            std::lock_guard l(mx);
            if (note.empty()) break;
        }
        SDL_Delay(10);
    }
    SDL_DestroyAudioStream(uscita);
    uscita = nullptr;
    note.clear();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void suona(Suono s, int nota) {
    if (!uscita || !g_settings.launcher_sounds) return;
    static constexpr float scala[] = {523.25f, 587.33f, 659.26f, 783.99f, 880, 1046.5f, 1174.66f, 1318.51f};
    std::lock_guard l(mx);
    const float volume = g_settings.volume / 100.0f;
    auto metti = [&](float hz, float dura, float forza, float dopo = 0) { note.push_back({hz, dura, forza * volume, (int)(dopo * kFreq)}); };
    switch (s) {
    case APERTURA:
        for (float dopo = 0.15f; const int i : {0, 2, 3, 5}) metti(scala[i], 0.7f, 0.10f, dopo), dopo += 0.09f;
        break;
    case SCELTA: metti(scala[std::clamp(nota, 0, 7)], 0.16f, 0.10f); break;
    case CAMBIO: metti(scala[4], 0.12f, 0.09f); break;
    case CONFERMA: metti(scala[3], 0.14f, 0.10f), metti(scala[5], 0.24f, 0.10f, 0.06f); break;
    case INDIETRO: metti(scala[3], 0.12f, 0.09f), metti(scala[1], 0.18f, 0.09f, 0.06f); break;
    case PARTENZA:
        for (float dopo = 0; const int i : {2, 3, 5, 7}) metti(scala[i], 0.45f, 0.12f, dopo), dopo += 0.07f;
        break;
    }
}

}  // namespace suoni
