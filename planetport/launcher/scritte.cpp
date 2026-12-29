// Le scritte e i pezzi piatti dei menu (vedi scritte.h).
#include "scritte.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "scena.h"
#include "text.h"

namespace scritte {

SDL_Renderer *ren;
float k = 1, W = 0, H = 0;

static std::map<std::string, text::Texture> testi;
void svuota_testi() {
    for (auto &[c, t] : testi) SDL_DestroyTexture(t.tex);
    testi.clear();
}

void riquadro(const SDL_FRect &r, float raggio, Colore c) {
    if (r.w <= 0 || r.h <= 0) return;
    raggio = std::min({raggio, r.w / 2, r.h / 2});
    constexpr int kArco = 8;
    std::vector<SDL_Vertex> v;
    std::vector<int> ix;
    v.push_back({{r.x + r.w / 2, r.y + r.h / 2}, c, {}});
    const SDL_FPoint centri[4] = {{r.x + r.w - raggio, r.y + r.h - raggio}, {r.x + raggio, r.y + r.h - raggio},
                                  {r.x + raggio, r.y + raggio}, {r.x + r.w - raggio, r.y + raggio}};
    for (int q = 0; q < 4; q++)
        for (int i = 0; i <= kArco; i++) {
            const float g = (q + (float)i / kArco) * (float)M_PI / 2, cx = std::cos(g), cy = std::sin(g);
            const float dentro = std::max(0.0f, raggio - 0.5f), fuori = raggio + 0.5f;
            const SDL_FPoint pd{centri[q].x + cx * dentro, centri[q].y + cy * dentro}, pf{centri[q].x + cx * fuori, centri[q].y + cy * fuori};
            v.push_back({pd, c, {}});
            v.push_back({pf, {c.r, c.g, c.b, 0}, {}});
        }
    const int n = 4 * (kArco + 1);
    for (int i = 0; i < n; i++) {
        const int d0 = 1 + 2 * i, d1 = 1 + 2 * ((i + 1) % n);
        ix.insert(ix.end(), {0, d0, d1, d0, d0 + 1, d1, d1, d0 + 1, d1 + 1});
    }
    SDL_RenderGeometry(ren, nullptr, v.data(), (int)v.size(), ix.data(), (int)ix.size());
}

static int lettere_in(const std::string &s) {
    return (int)std::count_if(s.begin(), s.end(), [](char c) { return ((unsigned char)c >> 6) != 2; });
}
float larghezza(const std::string &s, float dim, const Stile &st) { return text::width(s, dim * k, st.nero) + lettere_in(s) * dim * k * st.largo; }
float lettere(const std::string &s, float x, float y, float dim, const Stile &st, Allinea a, float massimo, float opaco) {
    if (s.empty()) return 0;
    if (massimo > 0)
        if (const float w = larghezza(s, dim, st); w > massimo * k) dim *= massimo * k / w;
    char chiave[80];
    snprintf(chiave, sizeof chiave, "|%.1f|%x|%x|%x|%.1f", dim, st.sopra, st.sotto, st.bordo, st.spesso);
    auto it = testi.find(s + chiave);
    text::Style t;
    t.stroke = st.spesso * k, t.spacing = dim * k * st.largo;
    if (it == testi.end()) {
        if (testi.size() > 500) svuota_testi();
        auto c8 = [](unsigned c) { return SDL_Color{(Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255}; };
        t.top = c8(st.sopra), t.bottom = c8(st.sotto), t.outline = c8(st.bordo);
        it = testi.emplace(s + chiave, text::render_styled(ren, s, dim * k, st.nero, t)).first;
    }
    const text::Texture &q = it->second;
    if (!q.tex) return 0;
    const float m = (float)text::styled_margin(t), w = q.w - 2 * m;
    const SDL_FRect d{std::round(x - m - (a == CENTRO ? w / 2 : a == DX ? w : 0)), std::round(y - q.h / 2.0f), (float)q.w, (float)q.h};
    SDL_SetTextureColorModFloat(q.tex, opaco, opaco, opaco);
    SDL_SetTextureAlphaModFloat(q.tex, opaco);
    SDL_RenderTexture(ren, q.tex, nullptr, &d);
    return w;
}
std::vector<std::string> a_capo(const std::string &s, float dim, const Stile &st, float largo) {  // (in pixel)
    std::vector<std::string> righe;
    std::string riga;
    for (size_t i = 0; i < s.size();) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        const std::string parola = s.substr(i, j - i), nuova = riga.empty() ? parola : riga + " " + parola;
        if (!riga.empty() && larghezza(nuova, dim, st) > largo) righe.push_back(riga), riga = parola;
        else riga = nuova;
        i = j + 1;
    }
    if (!riga.empty()) righe.push_back(riga);
    return righe;
}

void freccia(float x, float y, int verso) {
    const Colore c = rgb(0xEF3355);
    const SDL_Vertex t[3] = {{{x, y}, c, {}}, {{x - verso * 14 * k, y - 9 * k}, c, {}}, {{x - verso * 14 * k, y + 9 * k}, c, {}}};
    SDL_RenderGeometry(ren, nullptr, t, 3, nullptr, 0);
}
void valore(const std::string &s, float x, float y, float dim, const Stile &st, float massimo) {
    static const std::string punto = "   ·   ";
    const size_t i = s.find(punto);
    if (i == std::string::npos) return void(lettere(s, x, y, dim, st, CENTRO, massimo));
    // un tasto e un pulsante: in due colonne, uguali per tutte le righe
    lettere(s.substr(0, i), x - 80 * k, y, dim, st, CENTRO, massimo / 2 - 32);
    lettere(s.substr(i + punto.size()), x + 44 * k, y, dim, st, CENTRO, massimo / 2 + 32);
}

SDL_FRect linguetta(bool a_destra, const std::string &tasto, const char *cosa) {
    const bool lungo = lettere_in(tasto) > 1;  // (una lettera sta nel tondo; il nome di un tasto, da solo)
    const float wt = lungo ? larghezza(tasto, 17, kChiaro) + 12 * k : 38 * k, wc = larghezza(cosa, 21, kTasto);
    const float larga = std::max(200 * k, 40 * k + wt + wc + 62 * k), cy = H - 27 * k;
    const float x0 = a_destra ? W - larga : 0;
    const float dritto = std::round(larga - 70 * k);  // (in pixel interi, come l'angolo che gli sta accanto)
    const SDL_FRect piena{a_destra ? W - dritto : 0, H - 54 * k, dritto, 54 * k}, filo{piena.x, H - 54 * k, dritto, 3 * k};
    const float bordo = piena.x + (a_destra ? 0 : piena.w);
    scena::disegna(ren, scena::ANGOLO, scena::Vista{W, H, k, H / 2, 0}, bordo, H - 54 * k, 1, {1, 1, 1, 1}, a_destra);
    SDL_SetRenderDrawColorFloat(ren, 0x07 / 255.0f, 0x74 / 255.0f, 0x80 / 255.0f, 1);
    SDL_RenderFillRect(ren, &piena);
    SDL_SetRenderDrawColorFloat(ren, 0x8F / 255.0f, 0xE9 / 255.0f, 0xE0 / 255.0f, 1);
    SDL_RenderFillRect(ren, &filo);
    float x = a_destra ? W - 40 * k - wc - wt : 40 * k;
    if (lungo) {
        lettere(tasto, x, cy, 17, kChiaro);
    } else {
        riquadro({x, cy - 15 * k, 30 * k, 30 * k}, 15 * k, kBianco);
        riquadro({x + 3 * k, cy - 12 * k, 24 * k, 24 * k}, 12 * k, rgb(0x077480));
        lettere(tasto, x + 15 * k, cy, 18, {0xFFFFFF, 0xFFFFFF, 0, 0, 0, true}, CENTRO);
    }
    lettere(cosa, x + wt, cy, 21, kTasto);
    return {x0, H - 54 * k, larga, 54 * k};
}

}  // namespace scritte
