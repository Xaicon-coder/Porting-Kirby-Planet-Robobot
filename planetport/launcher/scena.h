// Quello che nel launcher non è testo: lo sfondo con le stelle e l'ingranaggio, il campo blu dentato delle pagine, i
// disegni di arte/ (SVG, tracciati alla grandezza della finestra: restano nitidi su ogni schermo). Poche forme piatte,
// perché giri anche su computer vecchi. Serve anche alla domanda sulla storia nel gioco (engine/runtime/story_choice.cpp),
// telefoni compresi.
#pragma once
#include <SDL3/SDL.h>

#include <vector>

namespace scena {

enum Disegno { TARGA, BARRA, ANGOLO, STELLA, STELLA_VUOTA, DISEGNI };

struct Vista {
    float W, H, k;  // la finestra in pixel, e i pixel per unità
    float cy;       // il centro delle pagine, in pixel
    float tempo;    // secondi: muove stelle e ingranaggi
};

void libera();  // (prima di chiudere il renderer)
void carattere(bool nostro);  // le scritte di text.h: il nostro carattere, o di nuovo quello di sistema
// d con il punto (0, 0) del suo SVG a (x, y); grande: volte la sua misura
void disegna(SDL_Renderer *r, Disegno d, const Vista &v, float x, float y, float grande = 1, SDL_FColor tinta = {1, 1, 1, 1}, bool specchio = false);
// immagine: quella scelta da chi gioca, al posto degli ingranaggi (nullptr: nessuna)
void sfondo(SDL_Renderer *r, const Vista &v, SDL_Texture *immagine = nullptr);
// il campo delle pagine, bordato da un ingranaggio girato di tanti gradi (più il giro lento di v.tempo); esce da sinistra:
// 0 fuori, 1 al suo posto
void campo(SDL_Renderer *r, const Vista &v, float gradi, float dentro);
// un disco con le righe da monitor; bordo: il suo anello
void disco(SDL_Renderer *r, const Vista &v, float x, float y, SDL_FColor bordo, float spesso);
// un'immagine quadrata (RGBA) ritagliata in un cerchio
void tonda(SDL_Renderer *r, SDL_Texture *t, float x, float y, float raggio);
// tutto scuro fuori da un cerchio che si chiude
void cerchio(SDL_Renderer *r, const Vista &v, float aperto);

// un'immagine piccola a pixel, quattro volte più grande con i contorni lisci
std::vector<Uint32> ingrandita(const std::vector<Uint32> &px, int lato);

}  // namespace scena
