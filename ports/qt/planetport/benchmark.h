// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
//
// Automatic benchmark: with the speed limit off, raises the resolution of the running game one
// step at a time and keeps the highest one that leaves a margin over full speed.

#pragma once

#include <vector>
#include "common/common_types.h"

namespace PlanetPort {

class Benchmark {
public:
    enum class State { Running, Done, NoFrames };

    struct Step {
        u32 resolution;
        double speed; ///< Slowest measured second, 1.0 being the speed of a real console.
    };

    static constexpr int SkippedSamples = 2;
    static constexpr int MeasuredSamples = 3;
    static constexpr int MaxEmptySamples = 15;
    static constexpr double RequiredSpeed = 1.4;

    explicit Benchmark(u32 max_resolution);

    /// Adds the figures of the last second. Returns true if Resolution() changed.
    bool AddSample(double speed, double game_fps);

    State GetState() const {
        return state;
    }
    /// Resolution to use now: the one being measured, then the chosen one.
    u32 Resolution() const;
    /// Whether the game reaches full speed at the chosen resolution.
    bool FullSpeed() const;
    const std::vector<Step>& Steps() const {
        return steps;
    }
    /// Seconds needed if every resolution is measured.
    int MaxSeconds() const;
    int Progress() const;

private:
    std::vector<u32> candidates;
    std::vector<Step> steps;
    State state = State::Running;
    u32 chosen;
    int samples = 0;
    int empty_samples = 0;
    double slowest = 0.0;
};

} // namespace PlanetPort
