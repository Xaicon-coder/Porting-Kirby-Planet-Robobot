// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
//
// The graphics settings that matter most, in one window.

#pragma once

#include <vector>
#include <QDialog>
#include <QString>
#include "citra_qt/planetport/graphics.h"

class QCheckBox;
class QComboBox;

namespace PlanetPort {

class GraphicsDialog : public QDialog {
    Q_OBJECT

public:
    GraphicsDialog(QWidget* parent, const std::vector<QString>& vulkan_devices, bool game_open);

    /// Stores the choices in the global settings. The caller saves them.
    void Apply() const;

private:
    ProfileValues Values() const;
    void ShowValues(const ProfileValues& values);
    void Refresh();

    QComboBox* profile;
    QComboBox* api;
    QComboBox* device;
    QComboBox* resolution;
    QComboBox* filter;
    QComboBox* speed;
    QCheckBox* accurate_mul;
    QCheckBox* async_shaders;
    QCheckBox* vsync;
    bool game_open;
};

} // namespace PlanetPort
