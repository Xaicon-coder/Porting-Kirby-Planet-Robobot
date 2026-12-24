// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QStandardItemModel>
#include <QVBoxLayout>
#include "citra_qt/planetport/graphics_dialog.h"

namespace PlanetPort {

namespace {

void Select(QComboBox* box, const QVariant& data, const QString& text_if_missing) {
    int index = box->findData(data);
    if (index < 0) {
        box->addItem(text_if_missing, data);
        index = box->count() - 1;
    }
    box->setCurrentIndex(index);
}

} // namespace

GraphicsDialog::GraphicsDialog(QWidget* parent, const std::vector<QString>& vulkan_devices,
                               bool game_open_)
    : QDialog(parent), game_open(game_open_) {
    setWindowTitle(tr("Impostazioni grafiche"));

    profile = new QComboBox;
    profile->addItem(tr("Prestazioni"), static_cast<int>(Profile::Performance));
    profile->addItem(tr("Bilanciato"), static_cast<int>(Profile::Balanced));
    profile->addItem(tr("Qualità"), static_cast<int>(Profile::Quality));
    profile->addItem(tr("Massimo"), static_cast<int>(Profile::Maximum));
    profile->addItem(tr("Personalizzato"), static_cast<int>(Profile::Custom));

    api = new QComboBox;
    api->addItem(QStringLiteral("OpenGL"), static_cast<int>(Settings::GraphicsAPI::OpenGL));
    if (!vulkan_devices.empty()) {
        api->addItem(QStringLiteral("Vulkan"), static_cast<int>(Settings::GraphicsAPI::Vulkan));
    }
    device = new QComboBox;
    for (std::size_t i = 0; i < vulkan_devices.size(); ++i) {
        device->addItem(vulkan_devices[i], static_cast<uint>(i));
    }

    resolution = new QComboBox;
    resolution->addItem(tr("Automatica (dimensione della finestra)"), 0u);
    for (uint factor = 1; factor <= 10; ++factor) {
        resolution->addItem(
            QStringLiteral("%1x (%2 x %3)").arg(factor).arg(400 * factor).arg(240 * factor),
            factor);
    }

    filter = new QComboBox;
    const auto add_filter = [this](const QString& name, Settings::TextureFilter value) {
        filter->addItem(name, static_cast<uint>(value));
    };
    add_filter(tr("Nessuno"), Settings::TextureFilter::NoFilter);
    add_filter(QStringLiteral("Anime4K"), Settings::TextureFilter::Anime4K);
    add_filter(QStringLiteral("Bicubic"), Settings::TextureFilter::Bicubic);
    add_filter(QStringLiteral("ScaleForce"), Settings::TextureFilter::ScaleForce);
    add_filter(QStringLiteral("xBRZ"), Settings::TextureFilter::xBRZ);
    add_filter(QStringLiteral("MMPX"), Settings::TextureFilter::MMPX);

    speed = new QComboBox;
    speed->addItem(tr("Normale (100%)"), 100.0);
    speed->addItem(QStringLiteral("150%"), 150.0);
    speed->addItem(QStringLiteral("200%"), 200.0);
    speed->addItem(tr("Senza limite"), 0.0);

    vsync = new QCheckBox(tr("Sincronia verticale (niente immagini spezzate)"));
    accurate_mul = new QCheckBox(tr("Calcoli precisi negli shader (meno errori grafici)"));
    async_shaders =
        new QCheckBox(tr("Shader preparati in parallelo (meno scatti, ma qualche oggetto può "
                         "apparire in ritardo)"));

    auto* form = new QFormLayout;
    form->addRow(tr("Profilo"), profile);
    form->addRow(tr("Risoluzione interna"), resolution);
    form->addRow(tr("Filtro delle texture"), filter);
    form->addRow(tr("Velocità del gioco"), speed);
    form->addRow(tr("Motore grafico"), api);
    form->addRow(tr("Scheda grafica"), device);
    form->addRow(vsync);
    form->addRow(accurate_mul);
    form->addRow(async_shaders);

    auto* note = new QLabel(
        game_open ? tr("Motore grafico, scheda e shader si cambiano a gioco chiuso.")
                  : tr("Tutte le altre opzioni sono in Emulazione > Configura."));
    note->setWordWrap(true);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(note);
    layout->addWidget(buttons);

    const auto& values = Settings::values;
    Select(api, static_cast<int>(values.graphics_api.GetValue(true)), tr("Software (lento)"));
    Select(device, values.physical_device.GetValue(true), tr("Predefinita"));
    Select(speed, values.frame_limit.GetValue(true),
           QStringLiteral("%1%").arg(values.frame_limit.GetValue(true)));
    vsync->setChecked(values.use_vsync.GetValue(true));
    ShowValues(CurrentValues());

    connect(profile, &QComboBox::activated, this, [this] {
        const auto chosen = static_cast<Profile>(profile->currentData().toInt());
        if (chosen != Profile::Custom) {
            ShowValues(ValuesOf(chosen));
        }
        Refresh();
    });
    for (QComboBox* box : {api, resolution, filter}) {
        connect(box, &QComboBox::activated, this, &GraphicsDialog::Refresh);
    }
    for (QCheckBox* box : {accurate_mul, async_shaders}) {
        connect(box, &QCheckBox::clicked, this, &GraphicsDialog::Refresh);
    }
    Refresh();
}

ProfileValues GraphicsDialog::Values() const {
    return {.resolution = resolution->currentData().toUInt(),
            .accurate_mul = accurate_mul->isChecked(),
            .async_shaders = async_shaders->isChecked(),
            .filter = static_cast<Settings::TextureFilter>(filter->currentData().toUInt())};
}

void GraphicsDialog::ShowValues(const ProfileValues& values) {
    Select(resolution, values.resolution, QStringLiteral("%1x").arg(values.resolution));
    Select(filter, static_cast<uint>(values.filter), tr("Altro"));
    accurate_mul->setChecked(values.accurate_mul);
    async_shaders->setChecked(values.async_shaders);
}

void GraphicsDialog::Refresh() {
    const bool vulkan =
        api->currentData().toInt() == static_cast<int>(Settings::GraphicsAPI::Vulkan);
    // Azahar has no Anime4K filter for Vulkan.
    const int anime4k = filter->findData(static_cast<uint>(Settings::TextureFilter::Anime4K));
    if (vulkan && filter->currentIndex() == anime4k) {
        filter->setCurrentIndex(0);
    }
    if (auto* model = qobject_cast<QStandardItemModel*>(filter->model())) {
        model->item(anime4k)->setEnabled(!vulkan);
    }
    api->setEnabled(!game_open);
    device->setEnabled(!game_open && vulkan);
    accurate_mul->setEnabled(!game_open);
    async_shaders->setEnabled(!game_open);
    profile->setCurrentIndex(profile->findData(static_cast<int>(MatchProfile(Values()))));
}

void GraphicsDialog::Apply() const {
    auto& settings = Settings::values;
    ApplyValues(Values());
    SetGlobalValue(settings.graphics_api,
                   static_cast<Settings::GraphicsAPI>(api->currentData().toInt()));
    if (device->count() > 0) {
        SetGlobalValue(settings.physical_device, device->currentData().toUInt());
    }
    SetGlobalValue(settings.frame_limit, speed->currentData().toDouble());
    SetGlobalValue(settings.use_vsync, vsync->isChecked());
}

} // namespace PlanetPort
