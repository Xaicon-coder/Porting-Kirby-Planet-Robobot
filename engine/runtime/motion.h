// The 3DS's motion sensors: the gyroscope and the accelerometer the game reads, from the ones of the gamepad or of the
// phone, and from a tilt given with the right stick, the keys T F G H or the mouse dragged with its right button
// (runtime/motion.cpp).
//
// The 3DS's frame, as hid:USER gives it: x to the left, y out of the touch screen, z towards the hinge (right-handed).
// The accelerometer gives the direction of gravity in g (at rest, face up: 0, -1, 0), the gyroscope degrees per second.
#pragma once
#include <SDL3/SDL.h>

namespace motion {

struct Vec {
    float x = 0, y = 0, z = 0;
};
struct Sample {
    Vec accel{0, -1, 0}, gyro;
};

// SDL's frames in the 3DS's: a gamepad held flat (x right, y up out of its face, z to the player), and a phone (x, y, z
// of the upright phone; the display's orientation says how it is held)
Vec from_gamepad(const float v[3]);
Vec from_phone(const float v[3], SDL_DisplayOrientation o);

// The console: real sensors plus the tilt. `advance` gives what they read after dt seconds
class Console {
public:
    // right and forward: 1 is kMaxTilt degrees (the right edge down; the top edge down)
    void tilt(float right, float forward) { want_[0] = forward, want_[1] = right; }
    void real(const Sample &s) { real_ = s; }  // (Sample{} without sensors)
    Sample advance(float dt);
    static constexpr float kMaxTilt = 40;

private:
    float want_[2] = {}, now_[2] = {};
    float q_[4] = {1, 0, 0, 0};
    Sample real_;
};

// What a still gyroscope reads (it is never quite 0, and the game would slowly turn): learnt while it lies still
class Bias {
public:
    Vec correct(const Vec &v, float dt);

private:
    Vec bias_, low_, high_, sum_;
    float time_ = 0;
    int n_ = 0;
};

// ---- the running game (UI thread, once per frame)
bool handle_event(const SDL_Event &ev);  // the sensors' events
// wanted: the game has them on; the stick (-1..1, up positive); mouse: the pointer may tilt
void poll(bool wanted, SDL_Gamepad *pad, SDL_Window *window, float stick_x, float stick_y, bool mouse);
// the next reading, dt seconds after the last one (HID thread)
Sample next(float dt);

}  // namespace motion
