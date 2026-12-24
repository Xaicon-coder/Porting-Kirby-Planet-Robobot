// Prova di filmati_hd.cpp: dà alla sostituzione i fotogrammi di un filmato finto, come farebbe il gioco, e controlla che
// tornino quelli giusti. Vedi prova_filmati.py, che lo compila e lo lancia.
//     prova_filmati <cartella filmati-hd> <fotogrammi rgb24 240x400> <primo fotogramma> <millisecondi per fotogramma> [pausa]
// Con `pausa`, prima di quel fotogramma sta ferma 6 secondi, scrive "pausa" e aspetta un altro secondo.
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

#include "filmati_hd.h"

int main(int c, char **v) {
    filmati::apri(v[1]);
    if (!filmati::pronti()) return printf("nessun filmato\n"), 1;
    std::ifstream f(v[2], std::ios::binary);
    std::vector<unsigned char> q(240 * 400 * 3);
    std::vector<uint32_t> t(256 * 512);
    const int primo = atoi(v[3]), pausa = c > 5 ? atoi(v[5]) : -1;
    f.seekg((std::streamoff)primo * (std::streamoff)q.size());
    int n = primo, sostituiti = 0, dopo = 0;
    double peggiore = 0;
    for (; f.read((char *)q.data(), (std::streamsize)q.size()); n++) {
        if (n == pausa) {
            SDL_Delay(6000);
            printf("pausa\n");
            fflush(stdout);
            SDL_Delay(1000);
        }
        for (size_t i = 0; i < t.size(); i++) t[i] = 0xFF000000u | (uint32_t)(i * 2654435761u >> 8);  // (memoria sporca fuori dal quadro)
        for (int y = 0; y < 400; y++)
            for (int x = 0; x < 240; x++) {
                const unsigned char *p = &q[(size_t)(y * 240 + x) * 3];
                t[(size_t)(511 - y) * 256 + x] = 0xFF000000u | p[0] | p[1] << 8 | p[2] << 16;
            }
        if (const filmati::Immagine hd = filmati::fotogramma(t.data())) {
            sostituiti++;
            if (pausa >= 0 && n >= pausa) dopo++;
            // il punto al centro di alcuni riquadri, nelle due immagini
            double d = 0;
            int punti = 0;
            for (int y = 10; y < 400; y += 20)
                for (int x = 10; x < 240; x += 20, punti++) {
                    const uint32_t a = t[(size_t)(511 - y) * 256 + x], b = (*hd)[(size_t)(2303 - y * 9 / 2 - 2) * 1152 + x * 9 / 2 + 2];
                    for (int s = 0; s < 24; s += 8) d += abs((int)(a >> s & 255) - (int)(b >> s & 255)) / 3.0;
                }
            peggiore = std::max(peggiore, d / punti);
        }
        SDL_Delay((Uint32)atoi(v[4]));
    }
    printf("%d %d %.2f %d\n", n - primo, sostituiti, peggiore, dopo);
    return 0;
}
