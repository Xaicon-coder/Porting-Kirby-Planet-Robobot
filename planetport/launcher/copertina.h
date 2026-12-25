// La copertina del launcher: cielo, stelle, pianeta e colline su piani diversi, che si spostano come le immagini in
// profondità del 3DS. I disegni sono in arte/ (SVG; i PNG accanto sono gli stessi, il doppio più grandi).
#pragma once
#include <SDL3/SDL.h>

namespace copertina {

struct Cielo {
    unsigned colori[4];  // dall'alto all'orizzonte, 0xRRGGBB
};
enum Icona { STORIA, DIFFICILE, SALVATAGGI, IMPOSTAZIONI, IN_DUE, ALBUM, TRAGUARDI, STELLA, LOGO };

void carica(SDL_Renderer *r);
void libera();

struct Vista {
    float W, H, k;             // la finestra in pixel, e i pixel per unità
    const Cielo *cielo;        // quello a cui arrivare; il passaggio è graduale
    float passo;               // secondi dal disegno di prima (negativo: niente movimento, subito tutto al suo posto)
    float guarda_x, guarda_y;  // da -1 a 1: dove si guarda
    float profondita;          // 0 piatta, 1 come nei disegni
    float entrata;             // 0-1: il pianeta e le colline arrivano al loro posto
    float fondo;               // quanto è alta la parte coperta in basso, in unità
};
void disegna(SDL_Renderer *r, const Vista &v);

void icona(SDL_Renderer *r, Icona i, const SDL_FRect &dove, double gradi = 0);
// tutto scuro fuori da un cerchio che si chiude
void cerchio(SDL_Renderer *r, const Vista &v, float aperto);

}  // namespace copertina
