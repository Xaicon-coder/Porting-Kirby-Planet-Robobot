// The time from a press to the picture that shows it, measured by the program itself (tests):
//   RECOMP_LAG="<button>@<x>/<y>[:<presses>]"   e.g. A@200/20:60
// presses a button (A, B, X, Y, L, R, START, SELECT, UP, DOWN, LEFT, RIGHT) again and again, at times spread evenly over
// the VBlank's period, and watches one pixel of the top screen (3DS coordinates): the first picture where it has another
// colour is the answer. The log then has the times ("[lag]"), and RECOMP_LAG_EXIT=1 closes the program. RECOMP_LAG_FROM=<n>
// waits for the nth VBlank, RECOMP_LAG_APART=<ms> is the time between an answer and the next press (400). The end of the
// measure is when the picture is handed over to the system: the display's own delay comes after it.
#pragma once
#include "rt.h"

namespace lag {
bool on();
void poll(u32 &buttons);                                  // the devices are being read: adds the button while it is down
void image(const u32 *px, int w, int h, int pitch);       // a new picture of the top screen
void presented(u64 vblank);                               // ...and it was handed over, at this VBlank
}  // namespace lag
