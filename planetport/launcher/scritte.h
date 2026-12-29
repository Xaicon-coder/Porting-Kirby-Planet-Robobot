// Le scritte e i pezzi piatti dei menu di PlanetPort: li usano il launcher e il menu durante la partita
// (engine/runtime/menu.cpp), telefoni compresi, così hanno la stessa faccia. Il disegno è in unità di k pixel.
#pragma once
#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace scritte {

// chi disegna le imposta a ogni fotogramma: launcher e gioco non hanno mai la finestra aperta insieme
extern SDL_Renderer *ren;
extern float k, W, H;  // k: pixel per unità; W x H: finestra in pixel

using Colore = SDL_FColor;
constexpr Colore rgb(unsigned c, float a = 1) { return {(c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, a}; }
constexpr Colore kBianco = rgb(0xFFFFFF);
enum Allinea { SX, CENTRO, DX };

// bianche o di un colore, con il bordo blu notte dei menu
struct Stile {
    unsigned sopra, sotto, bordo;
    float spesso;  // del bordo, in unità
    float largo;   // spazio tra le lettere, rispetto alla dimensione
    bool nero;     // il carattere più pesante
};
constexpr Stile kTitolo{0xFFFFFF, 0xFFFFFF, 0x08204A, 3.5f, 0.03f, true}, kScelto{0xFFFFFF, 0xC4F53C, 0x08204A, 4, 0.03f, true},
    kRiga{0xFFFFFF, 0xFFFFFF, 0x08275E, 2, 0.03f, false}, kRigaScelta{0xFFFFFF, 0xFFFFFF, 0xA85200, 2.5f, 0.03f, false},
    kNota{0xFFFFFF, 0xFFFFFF, 0x08275E, 2, 0.02f, false}, kChiaro{0xA9DCFF, 0xA9DCFF, 0, 0, 0.03f, false}, kTasto{0xFFFFFF, 0xFFFFFF, 0, 0, 0.03f, false},
    kAvviso{0xFFFFFF, 0xFFE27A, 0x7A2A00, 2, 0.02f, false}, kBuio{0x08204A, 0x08204A, 0, 0, 0.03f, false};


void svuota_testi();  // (quando cambia la finestra, e prima di chiudere il renderer)
void riquadro(const SDL_FRect &r, float raggio, Colore c);  // arrotondato, con i bordi sfumati di un pixel
float larghezza(const std::string &s, float dim, const Stile &st);
// con il centro della riga a y; massimo: la larghezza oltre cui si rimpicciolisce (in unità, 0: nessuna)
float lettere(const std::string &s, float x, float y, float dim, const Stile &st, Allinea a = SX, float massimo = 0, float opaco = 1);
std::vector<std::string> a_capo(const std::string &s, float dim, const Stile &st, float largo);  // (largo in pixel)
// il valore di una voce, centrato in x; "tasto   ·   pulsante" sta in due colonne
void valore(const std::string &s, float x, float y, float dim, const Stile &st, float massimo);
void freccia(float x, float y, int verso);  // rossa, con la punta a x
// una linguetta in basso, attaccata all'angolo: il tasto e che cosa fa. Dà il suo posto
SDL_FRect linguetta(bool a_destra, const std::string &tasto, const char *cosa);

}  // namespace scritte
