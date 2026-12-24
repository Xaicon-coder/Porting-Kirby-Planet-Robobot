// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.

#include <algorithm>
#include <utility>
#include <QAction>
#include <QActionGroup>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QToolBar>
#include "citra_qt/planetport/controller.h"
#include "citra_qt/planetport/graphics_dialog.h"
#include "citra_qt/planetport/updater.h"
#include "common/file_util.h"
#include "common/logging/log.h"
#include "common/scm_rev.h"

namespace PlanetPort {

namespace {

const QString KeySetUp = QStringLiteral("grafica/configurata");
const QString KeyAutomatic = QStringLiteral("grafica/automatica");
const QString KeyResolution = QStringLiteral("grafica/risoluzione_automatica");
const QString KeyMeasuredOn = QStringLiteral("grafica/misurata_su");
const QString KeyUpdates = QStringLiteral("aggiornamenti/automatici");
const QString KeyLastCheck = QStringLiteral("aggiornamenti/ultimo_controllo");

// Long enough for the logos to be over, so that the benchmark measures the game itself.
constexpr int SecondsBeforeBenchmark = 45;
constexpr int CountdownSeconds = 10;
constexpr int UpdateCheckDelayMs = 5000;
constexpr qint64 SecondsBetweenChecks = 12 * 60 * 60;

#ifdef _WIN32
constexpr bool UpdatesSupported = true;
#else
constexpr bool UpdatesSupported = false;
#endif

QString StorePath() {
    return QString::fromStdString(FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) +
                                  "planetport.ini");
}

} // namespace

Controller::Controller(Host host_)
    : QObject(host_.window), host(std::move(host_)), store(StorePath(), QSettings::IniFormat) {
    SetUpFirstRun();
    CreateMenu();
    CreateBanner();
    if (UpdatesSupported) {
        SetUpUpdates();
    }
    countdown_timer.setInterval(1000);
    connect(&countdown_timer, &QTimer::timeout, this, &Controller::CountDown);
}

Controller::~Controller() = default;

// --- Graphics -----------------------------------------------------------------------------------

void Controller::SetUpFirstRun() {
    if (store.value(KeySetUp, false).toBool()) {
        return;
    }
    store.setValue(KeySetUp, true);

    // Settings already changed by the user are left alone.
    const ProfileValues azahar_defaults{
        .resolution = 1, .accurate_mul = true, .async_shaders = false};
    if (!(CurrentValues() == azahar_defaults)) {
        store.setValue(KeyAutomatic, false);
        return;
    }
    const HardwareChoice choice = ChooseForHardware(host.vulkan_devices, host.gl_renderer);
    const u32 resolution = std::min(choice.resolution, MaxResolution());
    LOG_INFO(Frontend, "PlanetPort: first run, card \"{}\", {}, resolution {}x",
             choice.name.toStdString(),
             choice.api == Settings::GraphicsAPI::Vulkan ? "Vulkan" : "OpenGL", resolution);
    Settings::values.graphics_api = choice.api;
    Settings::values.physical_device = choice.physical_device;
    ApplyValues(AutomaticValues(resolution));
    store.setValue(KeyAutomatic, true);
    store.setValue(KeyResolution, resolution);
    AfterSettingsChange();
}

void Controller::AfterSettingsChange() {
    host.save_settings();
    RefreshProfileMenu();
}

bool Controller::IsAutomatic() const {
    return store.value(KeyAutomatic, false).toBool();
}

u32 Controller::AutomaticResolution() const {
    return std::clamp(store.value(KeyResolution, 2).toUInt(), 1u, MaxResolution());
}

u32 Controller::MaxResolution() const {
    const QScreen* screen = host.window->screen();
    return screen ? MaxResolutionForScreen(
                        qRound(screen->size().height() * screen->devicePixelRatio()))
                  : 4;
}

QString Controller::HardwareKey() const {
    const bool vulkan =
        Settings::values.graphics_api.GetValue(true) == Settings::GraphicsAPI::Vulkan;
    const u32 device = Settings::values.physical_device.GetValue(true);
    const QString card = !vulkan                               ? host.gl_renderer
                         : device < host.vulkan_devices.size() ? host.vulkan_devices[device]
                                                               : QString{};
    return QStringLiteral("%1 | %2 | %3x")
        .arg(vulkan ? QStringLiteral("Vulkan") : QStringLiteral("OpenGL"), card)
        .arg(MaxResolution());
}

void Controller::CreateMenu() {
    QMenuBar* bar = host.window->menuBar();
    auto* menu = new QMenu(QStringLiteral("PlanetPort"), bar);
    // Before "Help", which is the last one.
    const QList<QAction*> menus = bar->actions();
    bar->insertMenu(menus.isEmpty() ? nullptr : menus.last(), menu);

    QMenu* profiles = menu->addMenu(tr("Profilo grafico"));
    profile_actions = new QActionGroup(this);
    const std::pair<Profile, QString> entries[] = {
        {Profile::Automatic, tr("Automatico (scelto dal benchmark)")},
        {Profile::Performance, tr("Prestazioni (1x, per PC lenti)")},
        {Profile::Balanced, tr("Bilanciato (2x)")},
        {Profile::Quality, tr("Qualità (4x)")},
        {Profile::Maximum, tr("Massimo (8x, per schede grafiche potenti)")},
        {Profile::Custom, tr("Personalizzato")},
    };
    for (const auto& [profile, text] : entries) {
        QAction* action = profiles->addAction(text);
        action->setCheckable(true);
        action->setData(static_cast<int>(profile));
        profile_actions->addAction(action);
        connect(action, &QAction::triggered, this, [this, chosen = profile] {
            if (chosen == Profile::Custom) {
                OpenGraphicsDialog();
            } else {
                SelectProfile(chosen);
            }
        });
    }
    // Azahar's own windows change the same settings.
    connect(menu, &QMenu::aboutToShow, this, &Controller::RefreshProfileMenu);
    connect(profiles, &QMenu::aboutToShow, this, &Controller::RefreshProfileMenu);

    QAction* graphics = menu->addAction(tr("Impostazioni grafiche…"));
    connect(graphics, &QAction::triggered, this, &Controller::OpenGraphicsDialog);
    benchmark_action = menu->addAction(tr("Avvia il benchmark"));
    connect(benchmark_action, &QAction::triggered, this, [this] {
        if (!game_open) {
            QMessageBox::information(
                host.window, tr("Benchmark"),
                tr("Il benchmark misura il gioco vero: aprilo, raggiungi un punto in cui si gioca "
                   "e scegli di nuovo questa voce."));
            return;
        }
        StartBenchmark();
    });

    if (UpdatesSupported) {
        menu->addSeparator();
        update_action = menu->addAction(tr("Controlla aggiornamenti"));
        QAction* automatic = menu->addAction(tr("Aggiornamenti automatici"));
        automatic->setCheckable(true);
        automatic->setChecked(store.value(KeyUpdates, true).toBool());
        connect(automatic, &QAction::toggled, this,
                [this](bool on) { store.setValue(KeyUpdates, on); });
    }
    RefreshProfileMenu();
}

void Controller::RefreshProfileMenu() {
    if (!profile_actions) {
        return;
    }
    const ProfileValues current = benchmark ? values_before : CurrentValues();
    const Profile profile =
        IsAutomatic() && current == AutomaticValues(store.value(KeyResolution, 2).toUInt())
            ? Profile::Automatic
            : MatchProfile(current);
    for (QAction* action : profile_actions->actions()) {
        action->setChecked(action->data().toInt() == static_cast<int>(profile));
        action->setEnabled(!benchmark);
    }
    if (benchmark_action) {
        benchmark_action->setEnabled(!benchmark);
    }
}

void Controller::SelectProfile(Profile profile) {
    store.setValue(KeyAutomatic, profile == Profile::Automatic);
    ApplyValues(profile == Profile::Automatic ? AutomaticValues(AutomaticResolution())
                                              : ValuesOf(profile));
    if (profile == Profile::Automatic) {
        store.setValue(KeyResolution, AutomaticResolution());
        benchmark_offered = false;
    } else if (countdown_timer.isActive()) {
        countdown_timer.stop();
        HideBanner();
    }
    AfterSettingsChange();
}

void Controller::OpenGraphicsDialog() {
    StopBenchmark();
    const ProfileValues before = CurrentValues();
    GraphicsDialog dialog(host.window, host.vulkan_devices, game_open);
    if (dialog.exec() == QDialog::Accepted) {
        dialog.Apply();
        if (!(CurrentValues() == before)) {
            store.setValue(KeyAutomatic, false);
        }
        AfterSettingsChange();
    }
    RefreshProfileMenu();
}

// --- Benchmark ----------------------------------------------------------------------------------

void Controller::OnGameStarted() {
    game_open = true;
    played_seconds = 0;
    benchmark_offered = false;
}

void Controller::OnGameStopping() {
    StopBenchmark();
    game_open = false;
}

void Controller::OnPerfStats(double speed, double game_fps, bool paused) {
    if (paused) {
        return;
    }
    if (!benchmark) {
        if (game_fps >= 1.0) {
            ++played_seconds;
        }
        if (!benchmark_offered && played_seconds >= SecondsBeforeBenchmark && IsAutomatic() &&
            store.value(KeyMeasuredOn).toString() != HardwareKey() && !GameOverridesGraphics() &&
            host.may_change_speed() && banner->isHidden()) {
            AskBenchmark();
        }
        return;
    }

    if (!host.may_change_speed()) {
        StopBenchmark();
        return;
    }
    // The turbo key or the game itself may have changed the limit since the last second.
    Settings::is_temporary_frame_limit = true;
    Settings::temporary_frame_limit = 0;
    if (benchmark->AddSample(speed, game_fps)) {
        Settings::values.resolution_factor = benchmark->Resolution();
    }
    switch (benchmark->GetState()) {
    case Benchmark::State::Running:
        banner_text->setText(
            tr("Benchmark in corso, risoluzione %1x (%2 s su massimo %3). Il gioco va più veloce "
               "del normale.")
                .arg(benchmark->Resolution())
                .arg(benchmark->Progress())
                .arg(benchmark->MaxSeconds()));
        break;
    case Benchmark::State::Done:
        FinishBenchmark();
        break;
    case Benchmark::State::NoFrames:
        StopBenchmark();
        ShowBanner(tr("Benchmark interrotto: il gioco non sta disegnando nulla. Riprova dal menu "
                      "PlanetPort quando si gioca."),
                   {}, {}, tr("Chiudi"), {});
        break;
    }
}

void Controller::AskBenchmark() {
    benchmark_offered = true;
    countdown = CountdownSeconds;
    ShowBanner(
        {}, tr("Avvia ora"),
        [this] {
            countdown_timer.stop();
            StartBenchmark();
        },
        tr("Non ora"), [this] { countdown_timer.stop(); });
    CountDown();
    countdown_timer.start();
}

void Controller::CountDown() {
    if (countdown == 0) {
        countdown_timer.stop();
        HideBanner();
        StartBenchmark();
        return;
    }
    banner_text->setText(
        tr("Tra %1 s PlanetPort misura il PC per scegliere la grafica migliore. Dura circa %2 s e "
           "intanto il gioco va più veloce: mettiti in un punto sicuro.")
            .arg(countdown--)
            .arg(Benchmark(MaxResolution()).MaxSeconds()));
}

void Controller::StartBenchmark() {
    countdown_timer.stop();
    if (!game_open || benchmark) {
        return;
    }
    if (GameOverridesGraphics()) {
        ShowBanner(tr("Questo gioco ha impostazioni grafiche proprie, quindi il benchmark non può "
                      "cambiarle."),
                   {}, {}, tr("Chiudi"), {});
        return;
    }
    if (!host.may_change_speed()) {
        ShowBanner(tr("Il benchmark non si può fare in multiplayer o durante una registrazione."),
                   {}, {}, tr("Chiudi"), {});
        return;
    }
    values_before = CurrentValues();
    vsync_before = Settings::values.use_vsync.GetValue();
    benchmark = std::make_unique<Benchmark>(MaxResolution());
    for (QAction* action : host.settings_actions) {
        action->setEnabled(false);
    }
    Settings::values.use_vsync = false;
    Settings::values.resolution_factor = benchmark->Resolution();
    Settings::is_temporary_frame_limit = true;
    Settings::temporary_frame_limit = 0;
    RefreshProfileMenu();
    ShowBanner(tr("Benchmark in corso…"), {}, {}, tr("Annulla"), [this] { StopBenchmark(); });
}

void Controller::StopBenchmark() {
    if (countdown_timer.isActive()) {
        countdown_timer.stop();
        HideBanner();
    }
    if (!benchmark) {
        return;
    }
    benchmark.reset();
    Settings::ResetTemporaryFrameLimit();
    Settings::values.use_vsync = vsync_before;
    ApplyValues(values_before);
    for (QAction* action : host.settings_actions) {
        action->setEnabled(true);
    }
    HideBanner();
    RefreshProfileMenu();
}

void Controller::FinishBenchmark() {
    const u32 resolution = benchmark->Resolution();
    const bool full_speed = benchmark->FullSpeed();
    const std::vector<Benchmark::Step> steps = benchmark->Steps();
    StopBenchmark();

    for (const auto& step : steps) {
        LOG_INFO(Frontend, "PlanetPort: benchmark, resolution {}x, speed {:.0f}%", step.resolution,
                 step.speed * 100.0);
    }
    store.setValue(KeyAutomatic, true);
    store.setValue(KeyResolution, resolution);
    store.setValue(KeyMeasuredOn, HardwareKey());
    ApplyValues(AutomaticValues(resolution));
    AfterSettingsChange();

    ShowBanner(full_speed
                   ? tr("Benchmark finito: grafica impostata a %1x.").arg(resolution)
                   : tr("Benchmark finito: grafica impostata a %1x, ma questo PC non raggiunge la "
                        "velocità piena.")
                         .arg(resolution),
               tr("Dettagli"), [this, steps] { ShowBenchmarkDetails(steps); }, tr("Chiudi"), {});
}

void Controller::ShowBenchmarkDetails(const std::vector<Benchmark::Step>& steps) {
    QString text = tr("Velocità più bassa misurata senza limite. 100% è la velocità della console; "
                      "serve almeno il %1% per avere un margine nelle scene più pesanti.")
                       .arg(qRound(Benchmark::RequiredSpeed * 100)) +
                   QStringLiteral("\n");
    for (const auto& step : steps) {
        text += QStringLiteral("\n%1x (%2 x %3): %4%")
                    .arg(step.resolution)
                    .arg(400 * step.resolution)
                    .arg(240 * step.resolution)
                    .arg(qRound(step.speed * 100));
    }
    QMessageBox::information(host.window, tr("Benchmark"), text);
}

// --- Banner -------------------------------------------------------------------------------------

void Controller::CreateBanner() {
    // A toolbar, because nothing can be drawn over the window the game renders to.
    banner = new QToolBar(tr("Avvisi di PlanetPort"), host.window);
    banner->setObjectName(QStringLiteral("PlanetPortBanner"));
    banner->setMovable(false);
    banner->toggleViewAction()->setVisible(false);
    banner_text = new QLabel(banner);
    banner_text->setWordWrap(true);
    banner_text->setContentsMargins(8, 4, 8, 4);
    banner_text->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    banner->addWidget(banner_text);
    banner_accept = new QPushButton(banner);
    banner_dismiss = new QPushButton(banner);
    // The keyboard stays with the game.
    banner_accept->setFocusPolicy(Qt::NoFocus);
    banner_dismiss->setFocusPolicy(Qt::NoFocus);
    QAction* accept_action = banner->addWidget(banner_accept);
    accept_action->setObjectName(QStringLiteral("accept"));
    banner->addWidget(banner_dismiss);
    connect(banner_accept, &QPushButton::clicked, this, [this] {
        const auto callback = on_accept;
        HideBanner();
        if (callback) {
            callback();
        }
    });
    connect(banner_dismiss, &QPushButton::clicked, this, [this] {
        const auto callback = on_dismiss;
        HideBanner();
        if (callback) {
            callback();
        }
    });
    host.window->addToolBar(Qt::TopToolBarArea, banner);
    banner->hide();
}

void Controller::ShowBanner(const QString& text, const QString& accept,
                            std::function<void()> on_accept_, const QString& dismiss,
                            std::function<void()> on_dismiss_) {
    banner_text->setText(text);
    banner_accept->setText(accept);
    // In a toolbar the visibility of a widget follows its action.
    for (QAction* action : banner->actions()) {
        if (action->objectName() == QLatin1String("accept")) {
            action->setVisible(!accept.isEmpty());
        }
    }
    banner_dismiss->setText(dismiss);
    on_accept = std::move(on_accept_);
    on_dismiss = std::move(on_dismiss_);
    banner->show();
}

void Controller::HideBanner() {
    banner->hide();
    on_accept = {};
    on_dismiss = {};
    // An update that became ready while the banner was busy.
    QTimer::singleShot(0, this, &Controller::ShowPendingUpdate);
}

// --- Updates ------------------------------------------------------------------------------------

void Controller::SetUpUpdates() {
    const QString install_dir = QCoreApplication::applicationDirPath();
    Updater::CleanUp(install_dir);
    updater = std::make_unique<Updater>(Updater::Options{
        .current = QVersionNumber::fromString(QString::fromLatin1(Common::g_build_version)),
        .install_dir = install_dir,
    });

    connect(updater.get(), &Updater::UpToDate, this, [this] {
        store.setValue(KeyLastCheck, QDateTime::currentSecsSinceEpoch());
        if (std::exchange(manual_check, false)) {
            QMessageBox::information(host.window, tr("Aggiornamenti"),
                                     tr("Hai già la versione più recente di PlanetPort (%1).")
                                         .arg(QString::fromLatin1(Common::g_build_version)));
        }
    });
    connect(updater.get(), &Updater::Available, this, [this] {
        store.setValue(KeyLastCheck, QDateTime::currentSecsSinceEpoch());
        OfferUpdate();
    });
    connect(updater.get(), &Updater::Progress, this, [this](int percent) {
        update_action->setText(tr("Aggiornamento in download: %1%").arg(percent));
    });
    connect(updater.get(), &Updater::Ready, this, [this] {
        manual_check = false;
        update_action->setText(tr("Installa l'aggiornamento e riavvia"));
        ShowPendingUpdate();
    });
    connect(updater.get(), &Updater::Failed, this, [this](const QString& message) {
        LOG_WARNING(Frontend, "PlanetPort: update failed: {}", message.toStdString());
        update_action->setText(tr("Controlla aggiornamenti"));
        if (std::exchange(manual_check, false)) {
            QMessageBox::warning(host.window, tr("Aggiornamenti"), message);
        }
    });
    connect(update_action, &QAction::triggered, this, [this] {
        if (updater->GetState() == Updater::State::Ready) {
            restart_after_update = true;
            if (!host.window->close()) {
                restart_after_update = false;
            }
            return;
        }
        manual_check = true;
        updater->Check();
    });

    QTimer::singleShot(UpdateCheckDelayMs, this, [this] {
        const qint64 elapsed =
            QDateTime::currentSecsSinceEpoch() - store.value(KeyLastCheck, 0).toLongLong();
        // A negative value means that the clock was moved back.
        if (store.value(KeyUpdates, true).toBool() &&
            (elapsed < 0 || elapsed >= SecondsBetweenChecks)) {
            updater->Check();
        }
    });
}

void Controller::OfferUpdate() {
    if (manual_check) {
        const auto answer = QMessageBox::question(
            host.window, tr("Aggiornamenti"),
            tr("È disponibile PlanetPort %1 (%2 MB). Vuoi scaricarlo ora? Puoi continuare a "
               "giocare.")
                .arg(updater->Found()->version.toString())
                .arg(qRound(updater->Found()->size / 1e6)));
        if (answer != QMessageBox::Yes) {
            manual_check = false;
            return;
        }
    }
    updater->Download();
}

void Controller::ShowPendingUpdate() {
    if (!updater || updater->GetState() != Updater::State::Ready || !banner->isHidden() ||
        benchmark || property("update_shown").toBool()) {
        return;
    }
    setProperty("update_shown", true);
    ShowBanner(
        tr("PlanetPort %1 è pronto: si installa quando chiudi il programma. "
           "<a href=\"%2\">Novità</a>")
            .arg(updater->Found()->version.toString(),
                 updater->Found()->page.toString().toHtmlEscaped()),
        tr("Riavvia ora"), [this] { update_action->trigger(); }, tr("Più tardi"), {});
    banner_text->setOpenExternalLinks(true);
}

void Controller::OnClosing() {
    if (!updater || updater->GetState() != Updater::State::Ready) {
        return;
    }
    QString error;
    if (!updater->Install(&error)) {
        LOG_ERROR(Frontend, "PlanetPort: {}", error.toStdString());
        QMessageBox::warning(host.window, tr("Aggiornamenti"), error);
    }
    if (restart_after_update) {
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    }
}

} // namespace PlanetPort
