// The left stick in the menus (the launcher and the menu over the game): one step for each push, and a slow repeat while
// it is held. An analogue stick sends hundreds of small changes a second on both axes, so a push has a direction of its
// own, kept until that direction is let go: what the other axis does meanwhile does not count.
#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <map>

class MenuStick {
public:
    enum Way { NONE, UP, DOWN, LEFT, RIGHT };
    static constexpr int kPush = 20000, kLetGo = 12000;    // (of 32767)
    static constexpr Uint64 kFirst = 500, kNext = 200;     // ms before the first repeat, then between repeats

    // a gamepad event: the step it makes, if any
    Way event(const SDL_Event &ev, Uint64 now) {
        if (ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
            sticks.erase(ev.gdevice.which);
            if (owner == ev.gdevice.which) way = NONE;
        }
        if (ev.type != SDL_EVENT_GAMEPAD_AXIS_MOTION) return NONE;
        Stick &s = sticks[ev.gaxis.which];
        if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) s.x = ev.gaxis.value;
        else if (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) s.y = ev.gaxis.value;
        else return NONE;
        if (way && owner != ev.gaxis.which) return NONE;  // (one gamepad at a time)
        if (way && along(s) >= kLetGo) return NONE;
        way = NONE;
        if (std::max(std::abs(s.x), std::abs(s.y)) < kPush) return NONE;
        owner = ev.gaxis.which;
        way = std::abs(s.y) >= std::abs(s.x) ? (s.y > 0 ? DOWN : UP) : s.x > 0 ? RIGHT : LEFT;
        next = now + kFirst;
        return way;
    }
    // once a frame: the step of a stick held down, if it is time for one
    Way held(Uint64 now) {
        if (!way) return NONE;
        // (its release may have gone to someone else, such as a button being assigned)
        SDL_Gamepad *g = SDL_GetGamepadFromID(owner);
        const Stick s{g ? SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX) : 0, g ? SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY) : 0};
        if (along(s) < kLetGo) return way = NONE;
        if (now < next) return NONE;
        next = now + kNext;
        return way;
    }
    bool pushed() const { return way != NONE; }

private:
    struct Stick { int x = 0, y = 0; };
    int along(const Stick &s) const { return way == UP ? -s.y : way == DOWN ? s.y : way == LEFT ? -s.x : s.x; }
    std::map<SDL_JoystickID, Stick> sticks;
    SDL_JoystickID owner = 0;
    Way way = NONE;
    Uint64 next = 0;
};
