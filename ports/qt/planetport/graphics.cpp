// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.

#include <algorithm>
#include "citra_qt/planetport/graphics.h"

namespace PlanetPort {

namespace {

enum class CardKind { None, Software, Integrated, Dedicated };

CardKind KindOf(const QString& name) {
    const auto has = [&name](const char* text) {
        return name.contains(QLatin1String(text), Qt::CaseInsensitive);
    };
    if (name.trimmed().isEmpty()) {
        return CardKind::None;
    }
    if (has("llvmpipe") || has("lavapipe") || has("SwiftShader") || has("Basic Render") ||
        has("GDI Generic") || has("softpipe")) {
        return CardKind::Software;
    }
    if (has("GeForce") || has("NVIDIA") || has("Quadro") || has("Radeon RX") ||
        has("Radeon Pro") || has("Radeon(TM) RX") || has("Arc(TM) A") || has("Arc(TM) B")) {
        return CardKind::Dedicated;
    }
    return CardKind::Integrated;
}

} // namespace

ProfileValues ValuesOf(Profile profile) {
    switch (profile) {
    case Profile::Performance:
        return {.resolution = 1, .accurate_mul = false, .async_shaders = true};
    case Profile::Quality:
        return {.resolution = 4, .accurate_mul = true, .async_shaders = false};
    case Profile::Maximum:
        return {.resolution = 8, .accurate_mul = true, .async_shaders = false};
    default:
        return {.resolution = 2, .accurate_mul = true, .async_shaders = true};
    }
}

ProfileValues AutomaticValues(u32 resolution) {
    return {.resolution = resolution, .accurate_mul = resolution > 1, .async_shaders = true};
}

ProfileValues CurrentValues() {
    const auto& values = Settings::values;
    return {.resolution = values.resolution_factor.GetValue(true),
            .accurate_mul = values.shaders_accurate_mul.GetValue(true),
            .async_shaders = values.async_shader_compilation.GetValue(true),
            .filter = values.texture_filter.GetValue(true)};
}

Profile MatchProfile(const ProfileValues& values) {
    for (const Profile profile :
         {Profile::Performance, Profile::Balanced, Profile::Quality, Profile::Maximum}) {
        if (ValuesOf(profile) == values) {
            return profile;
        }
    }
    return Profile::Custom;
}

void ApplyValues(const ProfileValues& values) {
    SetGlobalValue(Settings::values.resolution_factor, values.resolution);
    SetGlobalValue(Settings::values.shaders_accurate_mul, values.accurate_mul);
    SetGlobalValue(Settings::values.async_shader_compilation, values.async_shaders);
    SetGlobalValue(Settings::values.texture_filter, values.filter);
}

bool GameOverridesGraphics() {
    const auto& values = Settings::values;
    return !values.resolution_factor.UsingGlobal() || !values.frame_limit.UsingGlobal() ||
           !values.use_vsync.UsingGlobal() || !values.shaders_accurate_mul.UsingGlobal() ||
           !values.async_shader_compilation.UsingGlobal() || !values.texture_filter.UsingGlobal();
}

HardwareChoice ChooseForHardware(const std::vector<QString>& vulkan_devices,
                                 const QString& gl_renderer) {
    std::size_t best = 0;
    CardKind vulkan = CardKind::None;
    for (std::size_t i = 0; i < vulkan_devices.size(); ++i) {
        if (const CardKind kind = KindOf(vulkan_devices[i]); kind > vulkan) {
            vulkan = kind;
            best = i;
        }
    }
    const CardKind gl = KindOf(gl_renderer);

    // OpenGL is azahar's default on Windows. Vulkan is chosen where OpenGL is missing, emulated,
    // on a slower card, or provided by the AMD and Intel drivers.
    const bool nvidia_gl = gl_renderer.contains(QLatin1String("NVIDIA"), Qt::CaseInsensitive) ||
                           gl_renderer.contains(QLatin1String("GeForce"), Qt::CaseInsensitive);
    const bool use_vulkan = vulkan > gl || (vulkan >= CardKind::Integrated && !nvidia_gl);
    const CardKind used = use_vulkan ? vulkan : gl;

    HardwareChoice choice{};
    choice.api = use_vulkan ? Settings::GraphicsAPI::Vulkan : Settings::GraphicsAPI::OpenGL;
    choice.physical_device = static_cast<u32>(best);
    choice.resolution = used == CardKind::Dedicated ? 4 : used == CardKind::Integrated ? 2 : 1;
    choice.name = use_vulkan ? vulkan_devices[best] : gl_renderer;
    return choice;
}

u32 MaxResolutionForScreen(int height_in_pixels) {
    return static_cast<u32>(std::clamp((height_in_pixels + 239) / 240, 2, 10));
}

} // namespace PlanetPort
