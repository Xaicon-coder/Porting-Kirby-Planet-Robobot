// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.

#include <algorithm>
#include "citra_qt/planetport/benchmark.h"

namespace PlanetPort {

Benchmark::Benchmark(u32 max_resolution) {
    for (const u32 resolution : {1u, 2u, 3u, 4u, 6u, 8u}) {
        if (resolution < max_resolution) {
            candidates.push_back(resolution);
        }
    }
    candidates.push_back(std::max(max_resolution, 1u));
    chosen = candidates.front();
}

bool Benchmark::AddSample(double speed, double game_fps) {
    if (state != State::Running) {
        return false;
    }
    // A loading game draws nothing and runs very fast: those seconds say nothing about the card.
    if (game_fps < 1.0) {
        if (++empty_samples >= MaxEmptySamples) {
            state = State::NoFrames;
        }
        return false;
    }
    if (++samples <= SkippedSamples) {
        return false;
    }
    slowest = samples == SkippedSamples + 1 ? speed : std::min(slowest, speed);
    if (samples < SkippedSamples + MeasuredSamples) {
        return false;
    }

    const u32 measured = candidates[steps.size()];
    steps.push_back({measured, slowest});
    samples = 0;
    const bool fast_enough = slowest >= RequiredSpeed;
    if (fast_enough) {
        chosen = measured;
    }
    if (!fast_enough || steps.size() == candidates.size()) {
        state = State::Done;
        return chosen != measured;
    }
    return true;
}

u32 Benchmark::Resolution() const {
    return state == State::Running ? candidates[steps.size()] : chosen;
}

bool Benchmark::FullSpeed() const {
    return std::any_of(steps.begin(), steps.end(), [this](const Step& step) {
        return step.resolution == chosen && step.speed >= 1.0;
    });
}

int Benchmark::MaxSeconds() const {
    return static_cast<int>(candidates.size()) * (SkippedSamples + MeasuredSamples);
}

int Benchmark::Progress() const {
    return static_cast<int>(steps.size()) * (SkippedSamples + MeasuredSamples) + samples;
}

} // namespace PlanetPort
