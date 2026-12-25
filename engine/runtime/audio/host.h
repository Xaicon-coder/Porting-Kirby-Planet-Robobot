// Host audio output (host_sdl.cpp).
#pragma once
#include <atomic>

#include "dsp_shared.h"

namespace audio::hle {
// Queues `n` stereo samples at 32728 Hz for playback (called from the DSP tick thread; never blocks
// for long). Does nothing until audio::init() has opened a device (except the optional WAV dump).
void host_output(const Sample *samples, size_t n);
// Number of samples currently waiting in the host stream (diagnostics/tests), -1 if no device.
int host_queued();
// Also given every frame of samples (the DSP tick thread): the second player's sound (runtime/coop.cpp).
extern std::atomic<void (*)(const Sample *samples, size_t n)> g_host_tap;
}  // namespace audio::hle
