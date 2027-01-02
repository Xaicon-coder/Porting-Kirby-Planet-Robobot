// The "preparing graphics" screen: before the game starts, the shaders of the known lists (shipped and the player's)
#pragma once
#include <SDL3/SDL.h>

namespace prepare {
// Returns at once when there is about a second of work or less. Any key, button or touch skips it: the rest is built in
// the background, as without the screen. quit: called if the window is closed meanwhile.
void run(SDL_Window *w, SDL_Renderer *r, void (*quit)());
}
