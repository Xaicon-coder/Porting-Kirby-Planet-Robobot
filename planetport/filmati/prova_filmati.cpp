// Prova di filmati_hd.cpp: dà alla sostituzione i fotogrammi di un filmato finto, come farebbe il gioco, e controlla che
// tornino quelli giusti. Vedi prova_filmati.py, che lo compila e lo lancia.
//     prova_filmati <cartella filmati-hd> <fotogrammi rgb24 240x400> <primo fotogramma> <millisecondi per fotogramma>
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

#include "filmati_hd.h"

int main(int, char **v) {
    filmati::apri(v[1]);
    if (!filmati::pronti()) return printf("nessun filmato\n"), 1;
    std::ifstream f(v[2], std::ios::binary);
    std::vector<unsigned char> q(240 * 400 * 3);
    std::vector<uint32_t> t(256 * 512);
    const int primo = atoi(v[3]);
    f.seekg((std::streamoff)primo * (std::streamoff)q.size());
    int n = primo, sostituiti = 0;
    double peggiore = 0;
    for (; f.read((char *)q.data(), (std::streamsize)q.size()); n++) {
        for (size_t i = 0; i < t.size(); i++) t[i] = 0xFF000000u | (uint32_t)(i * 2654435761u >> 8);  // (memoria sporca fuori dal quadro)
        for (int y = 0; y < 400; y++)
            for (int x = 0; x < 240; x++) {
                const unsigned char *p = &q[(size_t)(y * 240 + x) * 3];
                t[(size_t)(511 - y) * 256 + x] = 0xFF000000u | p[0] | p[1] << 8 | p[2] << 16;
            }
        if (const filmati::Immagine hd = filmati::fotogramma(t.data())) {
            sostituiti++;
            // il punto al centro di alcuni riquadri, nelle due immagini
            double d = 0;
            int punti = 0;
            for (int y = 10; y < 400; y += 20)
                for (int x = 10; x < 240; x += 20, punti++) {
                    const uint32_t a = t[(size_t)(511 - y) * 256 + x], b = (*hd)[(size_t)(2303 - y * 9 / 2 - 2) * 1152 + x * 9 / 2 + 2];
                    for (int c = 0; c < 24; c += 8) d += abs((int)(a >> c & 255) - (int)(b >> c & 255)) / 3.0;
                }
            peggiore = std::max(peggiore, d / punti);
        }
        SDL_Delay((Uint32)atoi(v[4]));
    }
    printf("%d %d %.2f\n", n - primo, sostituiti, peggiore);
    return 0;
}
