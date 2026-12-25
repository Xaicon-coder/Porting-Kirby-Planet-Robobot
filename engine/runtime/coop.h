// Playing with a second player over the network (planetport/rete): this computer runs the game, sends its screens and
// sound to the other player's PlanetPort and receives their controls. Written for PlanetPort.
//
// PLANETPORT_COOP=1 opens the game to a second player at launch; PLANETPORT_COOP_PORT=<port>;
// PLANETPORT_COOP_INVITE=<file> writes the invite there (it holds the session's key: not in the log), again when it
// changes; PLANETPORT_COOP_LOCAL=1 plays on this computer only (tests: no request to the router);
// PLANETPORT_COOP_SHARED=1 (tests) adds the second player's controls to the first's.
#pragma once
#include <string>

#include "rt.h"

namespace coop {

struct Pad {
    u32 buttons = 0;  // 3DS buttons (frontend.h)
    s16 cx = 0, cy = 0;
};
struct View {
    bool open = false, connected = false;
    std::string invite;  // empty: none yet
    std::string message, details;
};

bool available();  // built with the network libraries
void init();       // the environment's settings
bool open();
void close();      // (also before the process ends or restarts)
View view();

// UI thread, once per VBlank
bool connected();
bool wants_screen(int screen);  // the second player has just come in: this screen is needed even if it did not change
void screen(int screen, const u32 *rgba, int w, int h, int pitch);
void frame();       // after the frame's screens
void poll();        // takes the second player's controls for this frame

Pad second_pad();   // any thread: the second player's controls this frame (nothing pressed when there is none)
bool shared_pad();  // PLANETPORT_COOP_SHARED

}  // namespace coop
