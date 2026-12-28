// The question "which story?" over the game's own title: asked by the hard story's hooks (story_rules.cpp) on the
// game's thread, drawn and answered on the frontend's. The rest of the game goes on behind it.
#pragma once
#include <SDL3/SDL.h>

#include "cpu.h"

namespace story {
// The game's thread, in a dispatch hook: sleeps until the player has chosen, and says which (a Mode).
// RECOMP_STORY_CHOICE=original|hard answers for the tests.
int ask(CPU *c, int preselected);

// The frontend's thread
bool asking();                                             // the question is up: the game sees no input
bool choice_event(SDL_Window *win, const SDL_Event &ev);   // true if the question used the event
void choice_held(bool held);                               // while asking(): whether a button or the touch screen is
                                                           // held (the game must not take the choice's press as its own)
void choice_draw(SDL_Window *win, SDL_Renderer *ren);      // over the screens, in window pixels
}  // namespace story
