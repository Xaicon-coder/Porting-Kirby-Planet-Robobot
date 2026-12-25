// A second Kirby in Planet Robobot's story (0004000000183600, European version), for the second player (coop.h). The
// game's hero manager holds one hero: this makes a second manager for each room, with a hero of its own, and runs it
// after the game's at each step of the frame. Written for PlanetPort.
//
// The second Kirby comes in while a second player is connected. RECOMP_KIRBY2=1 (tests) always brings it in;
// RECOMP_KIRBY2=probe only logs the free memory of the game's heaps; RECOMP_KIRBY2=0 turns all of this off.
// RECOMP_KIRBY2_INPUT="frame:BUTTONS:duration,..." gives its controls (as RECOMP_INPUT, without touches and waits).
// RECOMP_KIRBY2_NO=<list> leaves pieces out, to find what breaks: join,update,draw,input,camera,hud,share,ride,doors,
// death,return,demo,color,memory,load,
// buttons. RECOMP_KIRBY2_TEST: see kirby2.cpp.
#pragma once

namespace kirby2 {
void init();  // after the game is loaded, before it starts
bool ready();          // this game can have a second Kirby
bool needs_restart();  // ... but was not started with the memory for it (PLANETPORT_COOP=1)
}
