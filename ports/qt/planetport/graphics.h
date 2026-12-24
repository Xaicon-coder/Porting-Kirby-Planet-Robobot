// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
//
// Graphics profiles: named sets of azahar's own settings.

#pragma once

#include <vector>
#include <QString>
#include "common/common_types.h"
#include "common/settings.h"

namespace PlanetPort {

enum class Profile { Automatic, Performance, Balanced, Quality, Maximum, Custom };

struct ProfileValues {
    u32 resolution;
    bool accurate_mul;
    bool async_shaders;
    Settings::TextureFilter filter = Settings::TextureFilter::NoFilter;

    bool operator==(const ProfileValues&) const = default;
};

/// Changes a global setting even while a game with its own settings is running.
template <typename Setting, typename Value>
void SetGlobalValue(Setting& setting, const Value& value) {
    // SetValue() writes the per-game value while a game with its own settings is running.
    const bool global = setting.UsingGlobal();
    if (!global) {
        setting.SetGlobal(true);
    }
    setting.SetValue(value);
    if (!global) {
        setting.SetGlobal(false);
    }
}

/// Values of the four fixed profiles.
ProfileValues ValuesOf(Profile profile);

/// Values used by the automatic profile for a resolution measured by the benchmark.
ProfileValues AutomaticValues(u32 resolution);

/// Values currently stored in the global (not per-game) settings.
ProfileValues CurrentValues();

/// The fixed profile that matches the values, or Custom.
Profile MatchProfile(const ProfileValues& values);

/// Stores the values in the global settings. The caller saves them.
void ApplyValues(const ProfileValues& values);

/// True if the running game has its own graphics settings, which hide the global ones.
bool GameOverridesGraphics();

/// First-run choice, made from the names of the graphics cards.
struct HardwareChoice {
    Settings::GraphicsAPI api;
    u32 physical_device;
    u32 resolution;
    QString name;
};
HardwareChoice ChooseForHardware(const std::vector<QString>& vulkan_devices,
                                 const QString& gl_renderer);

/// Highest useful resolution factor for a screen: the 3DS top screen is 240 pixels high.
u32 MaxResolutionForScreen(int height_in_pixels);

} // namespace PlanetPort
