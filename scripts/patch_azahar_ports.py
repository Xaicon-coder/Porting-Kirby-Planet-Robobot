#!/usr/bin/env python3
# PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
#
# Turns an azahar checkout (pinned in scripts/fetch_azahar.sh) into the PlanetPort sources for
# Android and Windows: name, icon, application id and data folder, no LibreSSL, no update checks
# against azahar's releases. The iOS app has its own patches (scripts/patch_azahar.py), so use a
# separate checkout: scripts/build_android.sh and scripts/build_windows.sh do.
#
# Every anchor must occur the expected number of times, otherwise the script stops. Idempotent.
#
# Usage: python3 scripts/patch_azahar_ports.py path/to/azahar

import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PORTS = ROOT / "ports"
REPO_URL = "https://github.com/Xaicon-coder/Porting-Kirby-Planet-Robobot"

ANDROID = "src/android/app"
KOTLIN = f"{ANDROID}/src/main/java/org/citra/citra_emu"
RES = f"{ANDROID}/src/main/res"

# (file, [(old, new), ...]): each old text must occur exactly once.
PATCHES = [
    # --- LibreSSL: its license is incompatible with the GPL -------------------------------------
    # HTTPS requests made by games fail; plain HTTP and multiplayer rooms are unaffected.
    (
        "externals/CMakeLists.txt",
        [
            (
                "# OpenSSL\nif (USE_SYSTEM_OPENSSL)\n",
                "# OpenSSL\nif (TRUE)\n"
                "    # PlanetPort: no LibreSSL, its license is incompatible with the GPL.\n"
                '    set(OPENSSL_LIBRARIES "")\n'
                "elseif (USE_SYSTEM_OPENSSL)\n",
            ),
            (
                "target_compile_options(httplib INTERFACE -DCPPHTTPLIB_OPENSSL_SUPPORT)\n"
                "target_link_libraries(httplib INTERFACE ${OPENSSL_LIBRARIES})\n",
                "# PlanetPort: httplib is built without TLS.\n",
            ),
        ],
    ),
    (
        "src/core/hle/service/ssl/ssl_c.cpp",
        [
            ("#include <openssl/rand.h>\n", "#include <cryptopp/osrng.h> // PlanetPort\n"),
            (
                "    RAND_bytes(out.data(), static_cast<int>(out.size()));\n",
                "    CryptoPP::AutoSeededRandomPool rng;\n"
                "    rng.GenerateBlock(out.data(), out.size());\n",
            ),
        ],
    ),
    (
        "src/core/hle/service/am/am.cpp",
        [
            (
                "#include <cryptopp/modes.h>\n#include <fmt/format.h>\n#include <openssl/rand.h>\n",
                "#include <cryptopp/modes.h>\n#include <cryptopp/osrng.h> // PlanetPort\n"
                "#include <fmt/format.h>\n",
            ),
            (
                "    RAND_bytes(key.data(), static_cast<int>(key.size()));\n"
                "    RAND_bytes(iv.data(), static_cast<int>(iv.size()));\n",
                "    CryptoPP::AutoSeededRandomPool rng;\n"
                "    rng.GenerateBlock(key.data(), key.size());\n"
                "    rng.GenerateBlock(iv.data(), iv.size());\n",
            ),
        ],
    ),
    (
        "src/core/hle/service/http/http_c.cpp",
        [
            (
                "                             std::vector<Context::RequestHeader>& pending_headers) {\n"
                "    httplib::Error error{-1};\n    X509* cert = nullptr;\n",
                "                             std::vector<Context::RequestHeader>& pending_headers) {\n"
                "#ifndef CPPHTTPLIB_OPENSSL_SUPPORT\n"
                "    // PlanetPort: built without TLS, report the request as failed.\n"
                '    LOG_ERROR(Service_HTTP, "HTTPS is not available in this build: {}", url_info.host);\n'
                "    state = RequestState::Completed;\n    FinishTransfer();\n#else\n"
                "    httplib::Error error{-1};\n    X509* cert = nullptr;\n",
            ),
            (
                "    FinishTransfer();\n}\n\n"
                "bool Context::ContentProvider(size_t offset, size_t length, httplib::DataSink& sink) {\n",
                "    FinishTransfer();\n#endif\n}\n\n"
                "bool Context::ContentProvider(size_t offset, size_t length, httplib::DataSink& sink) {\n",
            ),
        ],
    ),
    # --- Windows --------------------------------------------------------------------------------
    (
        "src/citra_meta/CMakeLists.txt",
        [
            (
                'set_target_properties(citra_meta PROPERTIES OUTPUT_NAME "azahar")',
                'set_target_properties(citra_meta PROPERTIES OUTPUT_NAME "PlanetPort")',
            )
        ],
    ),
    # Own data folder (%APPDATA%\PlanetPort), so an Azahar installation is left alone.
    (
        "src/common/common_paths.h",
        [
            (
                '#ifdef _WIN32\n#define EMU_DATA_DIR "Azahar"\n',
                '#ifdef _WIN32\n#define EMU_DATA_DIR "PlanetPort"\n',
            )
        ],
    ),
    (
        "src/citra_qt/citra_qt.cpp",
        [
            ('QStringLiteral("Azahar Developers")', 'QStringLiteral("PlanetPort")'),
            ('QStringLiteral("azahar_emu.org")', 'QStringLiteral("planetport.org")'),
            # PlanetPort menu: graphics profiles, benchmark, updates (ports/qt/planetport).
            (
                '#include "citra_qt/qt_image_interface.h"\n',
                '#include "citra_qt/planetport/controller.h"\n'
                '#include "citra_qt/qt_image_interface.h"\n',
            ),
            (
                "    physical_devices = GetVulkanPhysicalDevices();\n#endif\n",
                "    physical_devices = GetVulkanPhysicalDevices();\n#endif\n\n"
                "    planetport = new PlanetPort::Controller({\n"
                "        .window = this,\n"
                "        .settings_actions = {ui->action_Configure, "
                "ui->action_Configure_Current_Game},\n"
                "        .vulkan_devices = physical_devices,\n"
                "        .gl_renderer = gl_renderer,\n"
                "        .save_settings =\n"
                "            [this] {\n"
                "                config->Save();\n"
                "                UpdateStatusButtons();\n"
                "            },\n"
                "        .may_change_speed =\n"
                "            [this] {\n"
                "                const auto member = Network::GetRoomMember().lock();\n"
                "                return movie.GetPlayMode() == Core::Movie::PlayMode::None &&\n"
                "                       !(member && member->IsConnected());\n"
                "            },\n"
                "    });\n"
                "    connect(this, &GMainWindow::EmulationStarting, planetport,\n"
                "            &PlanetPort::Controller::OnGameStarted);\n"
                "    connect(this, &GMainWindow::EmulationStopping, planetport,\n"
                "            &PlanetPort::Controller::OnGameStopping);\n",
            ),
            (
                "    auto results = system.GetAndResetPerfStats();\n",
                "    auto results = system.GetAndResetPerfStats();\n"
                "    planetport->OnPerfStats(results.emulation_speed, results.game_fps,\n"
                "                            !emu_thread->IsRunning());\n",
            ),
            (
                "    InputCommon::Shutdown();\n    QWidget::closeEvent(event);\n",
                "    InputCommon::Shutdown();\n"
                "    planetport->OnClosing();\n"
                "    QWidget::closeEvent(event);\n",
            ),
        ],
    ),
    (
        "src/citra_qt/citra_qt.h",
        [
            (
                "namespace Service::AM {\n",
                "namespace PlanetPort {\nclass Controller;\n}\n\nnamespace Service::AM {\n",
            ),
            (
                "    bool auto_paused = false;\n",
                "    PlanetPort::Controller* planetport = nullptr;\n\n"
                "    bool auto_paused = false;\n",
            ),
        ],
    ),
    (
        "src/citra_qt/CMakeLists.txt",
        [
            (
                "    precompiled_headers.h\n",
                "    planetport/benchmark.cpp\n"
                "    planetport/benchmark.h\n"
                "    planetport/controller.cpp\n"
                "    planetport/controller.h\n"
                "    planetport/graphics.cpp\n"
                "    planetport/graphics.h\n"
                "    planetport/graphics_dialog.cpp\n"
                "    planetport/graphics_dialog.h\n"
                "    planetport/updater.cpp\n"
                "    planetport/updater.h\n"
                "    precompiled_headers.h\n",
            ),
            (
                "target_link_libraries(citra_qt PRIVATE nihstro-headers Qt6::Multimedia "
                "Qt6::Concurrent)\n",
                "target_link_libraries(citra_qt PRIVATE nihstro-headers Qt6::Multimedia "
                "Qt6::Concurrent)\n"
                "target_link_libraries(citra_qt PRIVATE Qt6::Network)\n"
                "add_subdirectory(planetport/tests)\n",
            ),
        ],
    ),
    (
        "CMakeLists.txt",
        [
            (
                "find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia Concurrent)",
                "find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia Concurrent Network Test)",
            )
        ],
    ),
    (
        "src/citra_qt/aboutdialog.ui",
        [
            (
                "Azahar is a free and open source 3DS emulator licensed under GPLv3 or any later "
                "version.",
                "PlanetPort è basato su Azahar, un emulatore 3DS libero e open source. Il "
                "programma è distribuito sotto GPLv3.",
            ),
            (
                "This software should not be used to play games you have not legally obtained.",
                "Usa solo giochi che possiedi e di cui hai fatto il dump tu.",
            ),
        ],
    ),
    # --- Android --------------------------------------------------------------------------------
    (
        f"{ANDROID}/build.gradle.kts",
        [
            (
                'applicationId = "org.azahar_emu.azahar"',
                'applicationId = "org.planetport.app"',
            ),
            (
                '                    "-DENABLE_GDBSTUB=OFF" // Disable GDB stub\n',
                '                    "-DENABLE_GDBSTUB=OFF", // Disable GDB stub\n'
                "                    // PlanetPort: same feature set as the iOS app.\n"
                '                    "-DENABLE_BUILTIN_KEYBLOB=OFF",\n'
                '                    "-DENABLE_WEB_SERVICE=OFF",\n'
                '                    "-DENABLE_SCRIPTING=OFF",\n'
                '                    "-DENABLE_LIBUSB=OFF",\n'
                '                    "-DENABLE_TESTS=OFF",\n'
                '                    "-DCITRA_WARNINGS_AS_ERRORS=OFF",\n'
                '                    "-DGIT_TAG=${getGitVersion()}"\n',
            ),
            ('            versionNameSuffix = "-vanilla"\n', ""),
            (
                '    if (System.getenv("GITHUB_ACTIONS") != null) {\n',
                '    if (System.getenv("GIT_TAG_NAME") != null) {\n',
            ),
        ],
    ),
    # azahar's releases are not updates of this app.
    (
        f"{KOTLIN}/fragments/GamesFragment.kt",
        [
            (
                "        if (!BuildConfig.DEBUG &&\n            !BuildUtil.isGooglePlayBuild &&\n",
                "        if (UpdateChecker.ENABLED &&\n            !BuildConfig.DEBUG &&\n"
                "            !BuildUtil.isGooglePlayBuild &&\n",
            )
        ],
    ),
    (
        f"{KOTLIN}/features/updatechecker/UpdateChecker.kt",
        [
            (
                "object UpdateChecker {\n",
                "object UpdateChecker {\n"
                "    // PlanetPort: azahar's releases are not updates of this app.\n"
                "    const val ENABLED = false\n",
            )
        ],
    ),
    (
        f"{KOTLIN}/features/settings/ui/SettingsFragmentPresenter.kt",
        [
            (
                """            add(
                SwitchSetting(
                    editingSettings,
                    BooleanSetting.CHECK_FOR_UPDATES,
                    R.string.check_for_updates,
                    R.string.check_for_updates_description,
                    BooleanSetting.CHECK_FOR_UPDATES.key,
                    BooleanSetting.CHECK_FOR_UPDATES.defaultValue,
                    isEnabled = !BuildConfig.DEBUG
                )
            )
""",
                "",
            ),
            (
                """                add(
                    SingleChoiceSetting(
                        editingSettings,
                        IntSetting.UPDATE_CHECK_CHANNEL,
                        R.string.update_check_channel,
                        R.string.update_check_channel_description,
                        R.array.updateCheckChannels,
                        R.array.updateCheckChannelsValues,
                        IntSetting.UPDATE_CHECK_CHANNEL.key,
                        IntSetting.UPDATE_CHECK_CHANNEL.defaultValue,
                        isEnabled = (
                            !BuildConfig.DEBUG &&
                                editingSettings.get(BooleanSetting.CHECK_FOR_UPDATES)
                            )
                    )
                )
""",
                "",
            ),
        ],
    ),
    (
        f"{RES}/values/strings.xml",
        [
            ("https://discord.gg/4ZjMpAp3M6", f"{REPO_URL}/issues"),
            (
                '<string name="website_link" translatable="false">https://azahar-emu.org/<',
                f'<string name="website_link" translatable="false">{REPO_URL}<',
            ),
            (
                '<string name="github_link" translatable="false">https://github.com/azahar-emu/azahar<',
                f'<string name="github_link" translatable="false">{REPO_URL}<',
            ),
            (
                '<string name="citra_description">An open-source 3DS emulator\\nLicensed',
                '<string name="citra_description">An open-source 3DS emulator based on Azahar'
                "\\nLicensed",
            ),
        ],
    ),
    (
        f"{RES}/values-it/strings.xml",
        [
            (
                '<string name="citra_description">Un emulatore 3DS open-source\\nRilasciato',
                '<string name="citra_description">Un emulatore 3DS open-source basato su Azahar'
                "\\nRilasciato",
            )
        ],
    ),
    (
        f"{RES}/values/ic_launcher_background.xml",
        [('"ic_launcher_background">#FFFFFF<', '"ic_launcher_background">#1E1244<')],
    ),
]

# Links of the About window (source text and translations must stay identical).
ABOUT_LINKS = [
    ("&quot;https://azahar-emu.org/&quot;", f"&quot;{REPO_URL}&quot;"),
    ("&quot;https://github.com/azahar-emu/azahar&quot;", f"&quot;{REPO_URL}&quot;"),
    (
        "&quot;https://github.com/azahar-emu/azahar/blob/master/license.txt&quot;",
        f"&quot;{REPO_URL}/blob/main/LICENSE&quot;",
    ),
]

# The visible name. "Azahar" stays where it names the project the app is based on.
NAME = re.compile(
    r"(?<!ArticSetupTool>)\bAzahar\b(?! (?:Emulator Project|Artic Setup Tool))(?!, un emulatore)"
)
KEEP_LINES = re.compile(r"^\s*//|basato su Azahar|based on Azahar|contributors_description")

ICONS = {
    "windows/planetport.ico": ["dist/azahar.ico"],
    "windows/planetport-512.png": ["dist/azahar.png"],
    "windows/planetport-256.png": [
        "dist/qt_themes/default/icons/256x256/azahar.png",
        "dist/qt_themes/default/icons_light/256x256/azahar.png",
    ],
    "android/drawable/ic_citra.xml": [f"{RES}/drawable/ic_citra.xml"],
    "android/drawable/ic_citra_full.xml": [f"{RES}/drawable/ic_citra_full.xml"],
    "android/drawable/ic_citra_monochrome.xml": [f"{RES}/drawable/ic_citra_monochrome.xml"],
}


def fail(message: str) -> None:
    print(f"error: {message}", file=sys.stderr)
    sys.exit(1)


def read(path: Path) -> str:
    if not path.is_file():
        fail(f"{path} not found (is this an azahar checkout at the pinned commit?)")
    return path.read_bytes().decode("utf-8").replace("\r\n", "\n")


def write(path: Path, text: str) -> None:
    path.write_bytes(text.encode("utf-8"))


def rename(text: str) -> str:
    return "\n".join(
        line if KEEP_LINES.search(line) else NAME.sub("PlanetPort", line)
        for line in text.split("\n")
    )


def main() -> None:
    if len(sys.argv) != 2:
        fail("usage: patch_azahar_ports.py path/to/azahar")
    azahar = Path(sys.argv[1]).resolve()
    if not (azahar / "CMakeLists.txt").is_file():
        fail(f"{azahar} is not an azahar checkout (run scripts/fetch_azahar.sh first)")
    # The marker is written last, so an interrupted run is reported instead of taken as done.
    marker = azahar / ".git" / "planetport-ports"
    if marker.is_file():
        print("azahar already patched for Android and Windows.")
        return

    # Check everything before writing anything.
    results = {}
    for relative, replacements in PATCHES:
        text = read(azahar / relative)
        for old, new in replacements:
            count = text.count(old)
            if count != 1:
                fail(f"{relative}: anchor found {count} times instead of once:\n{old}")
            text = text.replace(old, new)
        results[relative] = text

    qt = azahar / "src" / "citra_qt"
    named = [p for p in qt.rglob("*") if p.suffix in (".cpp", ".ui")]
    named += (azahar / "dist" / "languages").glob("*.ts")
    named += (azahar / RES).glob("values*/strings.xml")
    for path in named:
        relative = path.relative_to(azahar).as_posix()
        original = results.get(relative) or read(path)
        text = rename(original)
        if path.suffix == ".ts" or path.name == "aboutdialog.ui":
            for old, new in ABOUT_LINKS:
                text = text.replace(old, new)
        if text != original:
            results[relative] = text
    if results["src/citra_qt/aboutdialog.ui"].count(REPO_URL) != 3:
        fail("src/citra_qt/aboutdialog.ui: links not found")

    for relative, text in results.items():
        write(azahar / relative, text)
    for source, destinations in ICONS.items():
        for destination in destinations:
            if not (azahar / destination).is_file():
                fail(f"{destination} not found")
            shutil.copyfile(PORTS / source, azahar / destination)
    shutil.copytree(PORTS / "qt" / "planetport", qt / "planetport", dirs_exist_ok=True)
    for path in (PORTS / "android").glob("drawable-*/*.png"):
        shutil.copyfile(path, azahar / RES / path.parent.name / path.name)

    marker.write_text("patched\n")
    print(f"azahar patched for Android and Windows ({len(results)} files).")


if __name__ == "__main__":
    main()
