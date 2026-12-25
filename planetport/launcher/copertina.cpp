// La copertina del launcher (vedi copertina.h).
#include "copertina.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace copertina {
namespace {

const unsigned char kPianeta[] = {
#include "pianeta.inc"
};
const unsigned char kColline[] = {
#include "colline.inc"
};
const unsigned char kIcone[] = {
#include "icone.inc"
};

SDL_Texture *pianeta, *colline, *icone;
SDL_FColor cielo[4];
bool cielo_pronto;
float tempo, sx, sy;  // secondi passati; lo sguardo, che segue con calma

SDL_Texture *immagine(SDL_Renderer *r, const unsigned char *dati, size_t n) {
    SDL_Surface *s = SDL_LoadPNG_IO(SDL_IOFromConstMem(dati, n), true);
    SDL_Texture *t = s ? SDL_CreateTextureFromSurface(r, s) : nullptr;
    SDL_DestroySurface(s);
    return t;
}
SDL_FColor colore(unsigned c) { return {(c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, 1}; }

void anello(SDL_Renderer *r, float x, float y, float r0, SDL_FColor c0, float r1, SDL_FColor c1) {
    constexpr int N = 96;
    SDL_Vertex v[2 * (N + 1)];
    int ix[6 * N];
    for (int i = 0; i <= N; i++) {
        const float a = 2 * (float)M_PI * i / N, c = std::cos(a), s = std::sin(a);
        v[2 * i] = {{x + c * r0, y + s * r0}, c0, {}};
        v[2 * i + 1] = {{x + c * r1, y + s * r1}, c1, {}};
        if (i < N) {
            const int q[6] = {2 * i, 2 * i + 1, 2 * i + 3, 2 * i, 2 * i + 3, 2 * i + 2};
            std::copy(q, q + 6, ix + 6 * i);
        }
    }
    SDL_RenderGeometry(r, nullptr, v, 2 * (N + 1), ix, 6 * N);
}

// quattro colori in diagonale, con l'ultimo che continua fino in basso
void disegna_cielo(SDL_Renderer *r, const Vista &v) {
    constexpr float quote[] = {0, 0.34f, 0.58f, 0.74f, 1.2f};
    const float storto = v.W * 0.09f;
    SDL_Vertex p[12];
    int ix[30], n = 0;
    for (int i = 0; i < 6; i++) {
        const SDL_FColor &c = cielo[std::clamp(i - 1, 0, 3)];
        const float y = i ? quote[i - 1] * v.H : -storto;
        p[2 * i] = {{0, y + storto / 2}, c, {}};
        p[2 * i + 1] = {{v.W, y - storto / 2}, c, {}};
        if (i < 5)
            for (int q : {0, 1, 3, 0, 3, 2}) ix[n++] = 2 * i + q;
    }
    SDL_RenderGeometry(r, nullptr, p, 12, ix, n);
}

}  // namespace

void carica(SDL_Renderer *r) {
    pianeta = immagine(r, kPianeta, sizeof kPianeta);
    colline = immagine(r, kColline, sizeof kColline);
    icone = immagine(r, kIcone, sizeof kIcone);
    cielo_pronto = false;
    tempo = sx = sy = 0;
}
void libera() {
    for (SDL_Texture **t : {&pianeta, &colline, &icone}) {
        SDL_DestroyTexture(*t);
        *t = nullptr;
    }
}

void icona(SDL_Renderer *r, Icona i, const SDL_FRect &dove, double gradi) {
    if (!icone) return;
    const float lato = (float)icone->h;
    const SDL_FRect da{(int)i * lato, 0, lato, lato};
    SDL_RenderTextureRotated(r, icone, &da, &dove, gradi, nullptr, SDL_FLIP_NONE);
}

void disegna(SDL_Renderer *r, const Vista &v) {
    const bool ferma = v.passo < 0;
    const float dt = std::clamp(v.passo, 0.0f, 0.1f), k = v.k;
    tempo += dt;
    const float verso = ferma ? 1 : 1 - std::exp(-dt * 6), segue = ferma ? 1 : 1 - std::exp(-dt * 5);
    for (int i = 0; i < 4; i++) {
        const SDL_FColor c = colore(v.cielo->colori[i]);
        const float q = cielo_pronto ? verso : 1;
        cielo[i] = {cielo[i].r + (c.r - cielo[i].r) * q, cielo[i].g + (c.g - cielo[i].g) * q, cielo[i].b + (c.b - cielo[i].b) * q, 1};
    }
    cielo_pronto = true;
    sx += (v.guarda_x * v.profondita - sx) * segue;
    sy += (v.guarda_y * v.profondita - sy) * segue;
    disegna_cielo(r, v);

    const float larga = v.W / k, alta = v.H / k, libera = alta - v.fondo;  // in unità
    // le stelle piccole, lontane: restano fuori da dove si scrive
    for (int i = 0; i < 90; i++) {
        const float x = (float)(i * 397 % 1000) / 1000 * (larga + 40) - 20, y = (float)(i * 151 % 437) / 437 * libera * 0.9f;
        if (x < larga * 0.46f && y > 100) continue;
        const float luce = 0.45f + 0.2f * std::sin(tempo * (0.6f + i % 5 * 0.23f) + i);
        const float raggio = (1 + i % 3 * 0.6f) * k;
        const SDL_FColor c{1, 1, 1, luce}, via{1, 1, 1, 0};
        const float px = (x - sx * 6) * k, py = (y - sy * 3) * k;
        const SDL_FPoint d[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        SDL_Vertex q[5] = {{{px, py}, c, {}}};
        for (int j = 0; j < 4; j++) q[j + 1] = {{px + d[j].x * raggio * 1.8f, py + d[j].y * raggio * 1.8f}, via, {}};
        const int ix[12] = {0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 1};
        SDL_RenderGeometry(r, nullptr, q, 5, ix, 12);
    }

    const float arriva = 1 - v.entrata;
    // il pianeta: un alone, poi il disegno (620 x 440 unità, con il centro a 310, 220), che galleggia
    const float ingrandito = std::clamp(libera / 470, 1.0f, 1.3f), grande = ingrandito * k;
    const float px = (std::max(larga * 0.7f, larga - 326 * ingrandito) - sx * 16) * k;
    const float py = (libera * 0.57f - 5 - 5 * std::cos(tempo * 0.9f) + arriva * 70 - sy * 8) * k;
    anello(r, px, py, 0, {1, 1, 1, 0.5f}, 153 * grande, {1, 1, 1, 0.5f});
    anello(r, px, py, 153 * grande, {1, 1, 1, 0.5f}, 340 * grande, {1, 1, 1, 0});
    for (const auto &[x, y, lato, gradi] : {SDL_FRect{0.54f, 0.21f, 48, 12}, SDL_FRect{0.965f, 0.29f, 54, -10}, SDL_FRect{0.485f, 0.64f, 32, 20}})
        icona(r, STELLA, {(x * larga - lato / 2 - sx * 6) * k, (y * libera - lato / 2 - sy * 3) * k, lato * k, lato * k},
              gradi + 6 * std::sin(tempo * 0.8f + x * 9));
    if (pianeta) {
        const SDL_FRect d{px - 310 * grande, py - 220 * grande, 620 * grande, 440 * grande};
        SDL_RenderTextureRotated(r, pianeta, nullptr, &d, 1.2 * std::sin(tempo * 0.5f), nullptr, SDL_FLIP_NONE);
    }
    if (colline) {
        const float w = std::max(1340.0f, larga + 60), h = 400;
        const SDL_FRect d{((larga - w) / 2 - sx * 30) * k, (libera - 92 + arriva * 60 - sy * 6) * k, w * k, h * k};
        SDL_RenderTexture(r, colline, nullptr, &d);
    }
}

void cerchio(SDL_Renderer *r, const Vista &v, float aperto) {
    const SDL_FColor c = colore(0x150D38);
    const float x = v.W / 2, y = v.H * 0.42f, tutto = std::hypot(v.W, v.H);
    const float raggio = std::max(0.0f, aperto) * tutto * 0.62f;
    SDL_FColor via = c;
    via.a = 0;
    anello(r, x, y, std::max(0.0f, raggio - 1), via, raggio, c);
    anello(r, x, y, raggio, c, tutto, c);
}

}  // namespace copertina
