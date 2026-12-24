// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
//
// The "PlanetPort" menu of the main window: graphics profiles, automatic benchmark, updates.

#pragma once

#include <functional>
#include <memory>
#include <vector>
#include <QList>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QTimer>
#include "citra_qt/planetport/benchmark.h"
#include "citra_qt/planetport/graphics.h"

class QAction;
class QActionGroup;
class QLabel;
class QMainWindow;
class QMenu;
class QPushButton;
class QToolBar;

namespace PlanetPort {

class Updater;

class Controller : public QObject {
    Q_OBJECT

public:
    struct Host {
        QMainWindow* window;
        /// Azahar's own settings windows, unavailable while the benchmark changes the settings.
        QList<QAction*> settings_actions;
        std::vector<QString> vulkan_devices;
        QString gl_renderer;
        std::function<void()> save_settings;
        /// False when the speed must not change: recordings and multiplayer.
        std::function<bool()> may_change_speed;
    };

    explicit Controller(Host host);
    ~Controller() override;

    void OnGameStarted();
    void OnGameStopping();
    /// Called once a second while a game is open.
    void OnPerfStats(double speed, double game_fps, bool paused);
    /// Called when the program is closing, after the settings were saved.
    void OnClosing();

private:
    void SetUpFirstRun();
    void CreateMenu();
    void CreateBanner();
    void SetUpUpdates();

    void ShowBanner(const QString& text, const QString& accept, std::function<void()> on_accept,
                    const QString& dismiss, std::function<void()> on_dismiss);
    void HideBanner();

    void SelectProfile(Profile profile);
    void RefreshProfileMenu();
    void OpenGraphicsDialog();
    void AfterSettingsChange();

    bool IsAutomatic() const;
    u32 AutomaticResolution() const;
    u32 MaxResolution() const;
    /// Identifies what the benchmark result depends on: graphics card, API and screen.
    QString HardwareKey() const;

    void AskBenchmark();
    void CountDown();
    void StartBenchmark();
    void FinishBenchmark();
    void StopBenchmark();
    void ShowBenchmarkDetails(const std::vector<Benchmark::Step>& steps);

    void OfferUpdate();
    void ShowPendingUpdate();

    Host host;
    QSettings store;

    QActionGroup* profile_actions = nullptr;
    QAction* benchmark_action = nullptr;
    QAction* update_action = nullptr;

    QToolBar* banner = nullptr;
    QLabel* banner_text = nullptr;
    QPushButton* banner_accept = nullptr;
    QPushButton* banner_dismiss = nullptr;
    std::function<void()> on_accept;
    std::function<void()> on_dismiss;

    bool game_open = false;
    bool benchmark_offered = false;
    int played_seconds = 0;
    int countdown = 0;
    QTimer countdown_timer;
    std::unique_ptr<Benchmark> benchmark;
    ProfileValues values_before{};
    bool vsync_before = false;

    std::unique_ptr<Updater> updater;
    bool manual_check = false;
    bool restart_after_update = false;
};

} // namespace PlanetPort
