// Lo sfondo e i disegni del launcher (vedi scena.h).
#include "scena.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "text.h"

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#include "../../engine/third_party/nanosvg/nanosvg.h"
#include "../../engine/third_party/nanosvg/nanosvgrast.h"

namespace scena {
namespace {

const unsigned char kNormale[] = {
#include "mplus1p-normale.inc"
};
const unsigned char kGrassetto[] = {
#include "mplus1p-grassetto.inc"
};
const unsigned char kTarga[] = {
#include "targa.inc"
};
const unsigned char kBarra[] = {
#include "barra.inc"
};
const unsigned char kAngolo[] = {
#include "angolo.inc"
};
const unsigned char kStella[] = {
#include "stella.inc"
};
const unsigned char kStellaVuota[] = {
#include "stella-vuota.inc"
};
struct File {
    const unsigned char *dati;
    size_t n;
    float x, y;  // l'angolo del disegno rispetto al suo (0, 0): l'inizio di viewBox
};
constexpr File kFile[DISEGNI] = {{kTarga, sizeof kTarga, -8, -12}, {kBarra, sizeof kBarra, -2, -2}, {kAngolo, sizeof kAngolo, 0, 0},
                                 {kStella, sizeof kStella, -32, -32}, {kStellaVuota, sizeof kStellaVuota, -32, -32}};

std::map<std::pair<int, int>, SDL_Texture *> tracciati;  // (disegno, scala in centesimi)

SDL_Texture *traccia(SDL_Renderer *r, Disegno d, float scala) {
    const std::pair chiave{(int)d, (int)std::lround(scala * 100)};
    if (auto it = tracciati.find(chiave); it != tracciati.end()) return it->second;
    SDL_Texture *t = nullptr;
    std::string testo((const char *)kFile[d].dati, kFile[d].n);
    NSVGimage *im = nsvgParse(testo.data(), "px", 96);
    NSVGrasterizer *ra = nsvgCreateRasterizer();
    if (im && ra) {
        const int w = std::max(1, (int)std::ceil(im->width * scala)), h = std::max(1, (int)std::ceil(im->height * scala));
        std::vector<unsigned char> px((size_t)w * h * 4);
        nsvgRasterize(ra, im, 0, 0, scala, px.data(), w, h, w * 4);
        t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
        SDL_UpdateTexture(t, nullptr, px.data(), w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    nsvgDeleteRasterizer(ra);
    nsvgDelete(im);
    return tracciati[chiave] = t;
}

SDL_FColor colore(unsigned c, float a = 1) { return {(c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, a}; }
SDL_FColor mescola(SDL_FColor a, SDL_FColor b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}
SDL_FColor via(SDL_FColor c) { return c.a = 0, c; }

// triangoli raccolti e disegnati insieme
struct Forme {
    std::vector<SDL_Vertex> v;
    std::vector<int> i;
    int punto(float x, float y, SDL_FColor c) {
        v.push_back({{x, y}, c, {}});
        return (int)v.size() - 1;
    }
    void quadro(int a, int b, int c, int d) { i.insert(i.end(), {a, b, c, a, c, d}); }
    void rettangolo(float x, float y, float w, float h, SDL_FColor c) {
        const int a = punto(x, y, c), b = punto(x + w, y, c), d = punto(x + w, y + h, c), e = punto(x, y + h, c);
        quadro(a, b, d, e);
    }
    // un anello, o un cerchio pieno con r0 = 0, con i bordi sfumati di un pixel
    void anello(float x, float y, float r0, float r1, SDL_FColor c) {
        if (r1 <= 0) return;
        const int n = std::clamp((int)(r1 * 0.9f), 24, 360);
        const float q[4] = {std::max(0.0f, r0 - 0.5f), r0 > 0 ? r0 + 0.5f : 0, r1 - 0.5f, r1 + 0.5f};
        const SDL_FColor cq[4] = {via(c), c, c, via(c)};
        for (int g = r0 > 0 ? 0 : 1; g < 3; g++) {
            int prima[2] = {};
            for (int j = 0; j <= n; j++) {
                const float a = 2 * (float)M_PI * j / n, cx = std::cos(a), cy = std::sin(a);
                const int p0 = punto(x + cx * q[g], y + cy * q[g], cq[g]), p1 = punto(x + cx * q[g + 1], y + cy * q[g + 1], cq[g + 1]);
                if (j) quadro(prima[0], prima[1], p1, p0);
                prima[0] = p0, prima[1] = p1;
            }
        }
    }
    // i denti: tanti settori da r0 a r1, larghi `arco` radianti, uno ogni `passo`, a partire da `da`
    void denti(float x, float y, float r0, float r1, float arco, float passo, float da, SDL_FColor c) {
        const int n = (int)std::lround(2 * (float)M_PI / passo);
        for (int j = 0; j < n; j++) {
            const float a = da + j * passo, b = a + arco, s = 0.5f / r1;
            const int p[4] = {punto(x + std::cos(a) * r0, y + std::sin(a) * r0, c), punto(x + std::cos(b) * r0, y + std::sin(b) * r0, c),
                              punto(x + std::cos(b - s) * (r1 - 0.5f), y + std::sin(b - s) * (r1 - 0.5f), c),
                              punto(x + std::cos(a + s) * (r1 - 0.5f), y + std::sin(a + s) * (r1 - 0.5f), c)};
            quadro(p[0], p[1], p[2], p[3]);
            const int f[4] = {punto(x + std::cos(a - s) * r0, y + std::sin(a - s) * r0, via(c)), punto(x + std::cos(b + s) * r0, y + std::sin(b + s) * r0, via(c)),
                              punto(x + std::cos(b + s) * (r1 + 0.5f), y + std::sin(b + s) * (r1 + 0.5f), via(c)),
                              punto(x + std::cos(a - s) * (r1 + 0.5f), y + std::sin(a - s) * (r1 + 0.5f), via(c))};
            quadro(p[1], f[1], f[2], p[2]);
            quadro(p[2], f[2], f[3], p[3]);
            quadro(p[3], f[3], f[0], p[0]);
        }
    }
    void disegna(SDL_Renderer *r) {
        if (!i.empty()) SDL_RenderGeometry(r, nullptr, v.data(), (int)v.size(), i.data(), (int)i.size());
    }
};

// righe orizzontali da monitor dentro un cerchio (o in tutta la larghezza, raggio 0)
void righe(Forme &f, float x, float y, float raggio, float da, float a, float larga, float k, SDL_FColor c) {
    const int passo = std::max(2, (int)std::lround(4 * k)), alta = std::max(1, passo / 2);
    for (int q = (int)da / passo * passo; q < a; q += passo) {
        float x0 = 0, x1 = larga;
        if (raggio > 0) {
            const float d = q + alta / 2.0f - y, m = raggio * raggio - d * d;
            if (m <= 0) continue;
            x0 = std::max(0.0f, x - std::sqrt(m)), x1 = x + std::sqrt(m);
        }
        if (x1 > x0) f.rettangolo(x0, (float)q, x1 - x0, (float)alta, c);
    }
}

}  // namespace

void libera() {
    for (auto &[c, t] : tracciati) SDL_DestroyTexture(t);
    tracciati.clear();
}

void carattere(bool nostro) {
    static bool ora;  // (si può chiamare a ogni fotogramma)
    if (nostro == ora) return;
    ora = nostro;
    if (nostro) text::use_font(kNormale, sizeof kNormale, kGrassetto, sizeof kGrassetto);
    else text::use_font(nullptr, 0, nullptr, 0);
}

void disegna(SDL_Renderer *r, Disegno d, const Vista &v, float x, float y, float grande, SDL_FColor tinta, bool specchio) {
    if (tracciati.size() > 40) libera();
    SDL_Texture *t = traccia(r, d, v.k * grande);
    if (!t) return;
    SDL_SetTextureColorModFloat(t, tinta.r, tinta.g, tinta.b);
    SDL_SetTextureAlphaModFloat(t, tinta.a);
    const float px = kFile[d].x * v.k * grande, py = kFile[d].y * v.k * grande;
    const SDL_FRect q{specchio ? x - px - t->w : x + px, y + py, (float)t->w, (float)t->h};
    SDL_RenderTextureRotated(r, t, nullptr, &q, 0, nullptr, specchio ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
}

void sfondo(SDL_Renderer *r, const Vista &v, SDL_Texture *immagine) {
    const float k = v.k;
    if (immagine) {
        // riempie la finestra e si avvicina appena, avanti e indietro; a sinistra si scurisce, sotto le scritte
        const float s = std::max(v.W / immagine->w, v.H / immagine->h) * (1.03f - 0.03f * std::cos(v.tempo * 0.12f));
        const SDL_FRect d{(v.W - immagine->w * s) / 2, (v.H - immagine->h * s) / 2, immagine->w * s, immagine->h * s};
        SDL_RenderTexture(r, immagine, nullptr, &d);
        Forme f;
        const SDL_FColor c = colore(0x061C48, 0.85f);
        const float x = std::min(v.W, 860 * k);
        const int a = f.punto(0, 0, c), b = f.punto(x, 0, via(c)), e = f.punto(x, v.H, via(c)), g = f.punto(0, v.H, c);
        f.quadro(a, b, e, g);
        f.disegna(r);
        return;
    }
    const SDL_FColor alto = colore(0x0D3D8C), basso = colore(0x1259B6), segno = colore(0x1B66C2);
    Forme f;
    const int a = f.punto(0, 0, alto), b = f.punto(v.W, 0, alto), c = f.punto(v.W, v.H, basso), d = f.punto(0, v.H, basso);
    f.quadro(a, b, c, d);
    // un ingranaggio grande e uno piccolo che girano insieme, a destra; nel vuoto del primo c'è una stella
    const float x = v.W - 262 * k, y = v.cy - 20 * k, g = v.tempo * 0.045f;
    const float passo = 2 * (float)M_PI / 28;
    f.denti(x, y, 268 * k, 306 * k, passo * 0.52f, passo, g, segno);
    f.anello(x, y, 196 * k, 270 * k, segno);
    const float passo2 = 2 * (float)M_PI / 14, x2 = x - 352 * k, y2 = y + 304 * k;
    f.denti(x2, y2, 116 * k, 150 * k, passo2 * 0.52f, passo2, -g * 2 + 0.1f, segno);
    f.anello(x2, y2, 66 * k, 118 * k, segno);
    righe(f, 0, 0, 0, 0, v.H, v.W, k, colore(0x08204A, 0.13f));
    f.disegna(r);
    disegna(r, STELLA, v, x, y, 4.1f, colore(0x2A7AD6));
    // stelline che salgono piano; a sinistra, sotto le scritte, sono più spente
    struct Stellina { float x, y, grande, svelta; bool piena; };
    static constexpr Stellina s[] = {{0.05f, 0.90f, 0.62f, 5, true}, {0.13f, 0.12f, 0.40f, 4, false}, {0.36f, 0.78f, 0.45f, 6, false}, {0.47f, 0.30f, 0.70f, 7, true},
                                     {0.55f, 0.62f, 0.42f, 5, false}, {0.60f, 0.08f, 0.50f, 4, false}, {0.70f, 0.88f, 0.85f, 8, true}, {0.78f, 0.05f, 0.62f, 6, true},
                                     {0.93f, 0.16f, 0.45f, 5, false}, {0.97f, 0.66f, 0.72f, 7, true}, {0.88f, 0.95f, 0.45f, 4, false}, {0.28f, 0.46f, 0.36f, 4, false}};
    const float alta = v.H / k + 80;
    for (const Stellina &q : s) {
        const float sy = std::fmod(q.y * alta - v.tempo * q.svelta + 100 * alta, alta) - 40;
        disegna(r, q.piena ? STELLA : STELLA_VUOTA, v, q.x * v.W, sy * k, q.grande, colore(0x4FA6F2, q.x < 0.45f ? 0.5f : 0.95f));
    }
}

void campo(SDL_Renderer *r, const Vista &v, float gradi, float dentro) {
    const float k = v.k, x = (180 - (1 - dentro) * 900) * k, y = v.cy;
    // agli scatti di chi sceglie si somma un giro lento, di un dente ogni tre secondi (fermo se v.tempo non scorre)
    const float g = (gradi + std::fmod(v.tempo * 1.5f, 360.0f)) * (float)M_PI / 180;
    const SDL_FColor notte = colore(0x08204A), verde = colore(0x2BA7AF);
    // (con finestre alte il cerchio cresce, per non lasciare scoperte le righe)
    const float R = std::max(1.0f, v.H / k / 1000) * k, passo = 2 * (float)M_PI / 80;
    Forme f;
    f.denti(x, y, 640 * R, 688 * R, passo * 0.614f, passo, g - 0.0045f, notte);
    f.anello(x, y, 640 * R, 664.5f * R, notte);
    f.denti(x, y, 640 * R, 685 * R, passo * 0.5f, passo, g, verde);
    f.anello(x, y, 632 * R, 662 * R, verde);
    // il blu, più chiaro verso il centro della pagina
    const float cx = x + 220 * k, cy = y - 30 * k, raggio = 633 * R;
    auto tinta = [&](float px, float py) {
        const float d = std::hypot(px - cx, py - cy) / (560 * R);
        return d < 0.6f ? mescola(colore(0x0C8BE0), colore(0x0664C6), d / 0.6f) : mescola(colore(0x0664C6), colore(0x0A3F9A), std::min(1.0f, (d - 0.6f) / 0.4f));
    };
    constexpr int N = 120, G = 14;
    const int primo = (int)f.v.size();
    for (int j = 0; j <= G; j++)
        for (int i = 0; i <= N; i++) {
            const float a = 2 * (float)M_PI * i / N, d = raggio * j / G, px = x + std::cos(a) * d, py = y + std::sin(a) * d;
            f.punto(px, py, tinta(px, py));
            // (nel centro, triangoli: con due punti nello stesso posto il disegno senza scheda video lasciava dei buchi)
            if (i && j == 1) f.i.insert(f.i.end(), {primo, primo + N + 1 + i - 1, primo + N + 1 + i});
            else if (i && j) f.quadro(primo + (j - 1) * (N + 1) + i - 1, primo + j * (N + 1) + i - 1, primo + j * (N + 1) + i, primo + (j - 1) * (N + 1) + i);
        }
    righe(f, x, y, raggio, 0, v.H, v.W, k, colore(0x08204A, 0.16f));
    f.anello(x, y, 648.5f * R, 651.5f * R, colore(0x5FD0CB));
    f.anello(x, y, 630 * R, 634 * R, notte);
    f.disegna(r);
    const float alto = v.cy - 360 * k;
    struct { float x, y, grande; bool piena; } s[] = {{672, 636, 1, true}, {570, 650, 0.62f, false}, {765, 470, 0.54f, false}, {60, 640, 0.77f, true}, {742, 150, 0.46f, false}};
    for (const auto &q : s) disegna(r, q.piena ? STELLA : STELLA_VUOTA, v, x + (q.x - 180) * k, alto + q.y * k, q.grande, colore(0x2FB4F2));
}

void disco(SDL_Renderer *r, const Vista &v, float x, float y, SDL_FColor bordo, float spesso) {
    const float k = v.k;
    const SDL_FColor notte = colore(0x08204A);
    Forme f;
    f.anello(x, y, 0, 114 * k, notte);
    f.anello(x, y, 0, 110 * k, colore(0x1F2F8A));
    f.anello(x, y, 0, 101 * k, colore(0x2BA7AF));
    // la metà alta più chiara, con il bordo basso incurvato
    constexpr int N = 48;
    int prima[2] = {};
    for (int i = 0; i <= N; i++) {
        const float t = 2.0f * i / N - 1, px = x + t * 92 * k;
        const int a = f.punto(px, y - std::sqrt(std::max(0.0f, 1 - t * t)) * 92 * k, colore(0x55C9C6)), b = f.punto(px, y + 21 * (1 - t * t) * k, colore(0x55C9C6));
        if (i) f.quadro(prima[0], a, b, prima[1]);
        prima[0] = a, prima[1] = b;
    }
    righe(f, x, y, 93 * k, y - 94 * k, y + 94 * k, v.W, k, colore(0x08204A, 0.16f));
    f.anello(x, y, (101 - spesso / 2) * k, (101 + spesso / 2) * k, bordo);
    f.disegna(r);
}

void tonda(SDL_Renderer *r, SDL_Texture *t, float x, float y, float raggio) {
    constexpr int N = 64;
    std::vector<SDL_Vertex> v{{{x, y}, {1, 1, 1, 1}, {0.5f, 0.5f}}};
    std::vector<int> i;
    for (int g = 0; g < 2; g++)
        for (int j = 0; j < N; j++) {
            const float a = 2 * (float)M_PI * j / N, q = raggio + (g ? 0.5f : -0.5f);
            v.push_back({{x + std::cos(a) * q, y + std::sin(a) * q}, {1, 1, 1, g ? 0.0f : 1.0f}, {0.5f + std::cos(a) * 0.5f, 0.5f + std::sin(a) * 0.5f}});
            const int p = 1 + j, s = 1 + (j + 1) % N;
            if (!g) i.insert(i.end(), {0, p, s});
            else i.insert(i.end(), {p, p + N, s + N, p, s + N, s});
        }
    SDL_RenderGeometry(r, t, v.data(), (int)v.size(), i.data(), (int)i.size());
}

void cerchio(SDL_Renderer *r, const Vista &v, float aperto) {
    const float tutto = std::hypot(v.W, v.H);
    Forme f;
    f.anello(v.W / 2, v.H / 2, std::max(0.6f, aperto * tutto * 0.55f), tutto, colore(0x061633));
    f.disegna(r);
}

std::vector<Uint32> ingrandita(const std::vector<Uint32> &px, int lato) {
    std::vector<Uint32> v = px;
    for (int giro = 0; giro < 2; giro++, lato *= 2) {  // (Scale2x, due volte)
        std::vector<Uint32> g((size_t)lato * lato * 4);
        for (int y = 0; y < lato; y++)
            for (int x = 0; x < lato; x++) {
                auto p = [&](int dx, int dy) { return v[(size_t)std::clamp(y + dy, 0, lato - 1) * lato + std::clamp(x + dx, 0, lato - 1)]; };
                const Uint32 e = p(0, 0), b = p(0, -1), d = p(-1, 0), f = p(1, 0), h = p(0, 1);
                const bool bordo = b != h && d != f;
                Uint32 *q = &g[(size_t)(2 * y) * 2 * lato + 2 * x];
                q[0] = bordo && d == b ? d : e, q[1] = bordo && b == f ? f : e;
                q[2 * lato] = bordo && d == h ? d : e, q[2 * lato + 1] = bordo && h == f ? f : e;
            }
        v.swap(g);
    }
    return v;
}

}  // namespace scena
