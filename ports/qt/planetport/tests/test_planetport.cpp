// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
//
// Tests of the profiles, the benchmark and the updater. scripts/build_windows.sh runs them.

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include "citra_qt/planetport/benchmark.h"
#include "citra_qt/planetport/graphics.h"
#include "citra_qt/planetport/updater.h"

using namespace PlanetPort;

namespace {

#ifdef _WIN32
const QString Program = QStringLiteral("PlanetPort.exe");
#else
const QString Program = QStringLiteral("PlanetPort");
#endif
const QString Prefix = QStringLiteral("https://example.org/download/");
const QString GoodDigest = QStringLiteral("sha256:") + QString(64, QLatin1Char('a'));

QByteArray ReleaseJson(const QString& tag, const QString& url, const QString& digest, qint64 size,
                       const QString& flag = {}) {
    const auto asset = [&](const QString& name) {
        return QJsonObject{{QStringLiteral("name"), name},
                           {QStringLiteral("browser_download_url"), url},
                           {QStringLiteral("digest"), digest},
                           {QStringLiteral("size"), size}};
    };
    QJsonObject release{
        {QStringLiteral("tag_name"), tag},
        {QStringLiteral("html_url"), QStringLiteral("https://example.org/") + tag},
        {QStringLiteral("assets"), QJsonArray{asset(QStringLiteral("altro.txt")),
                                              asset(QStringLiteral("PlanetPort-windows.zip"))}}};
    if (!flag.isEmpty()) {
        release[flag] = true;
    }
    return QJsonDocument(release).toJson();
}

QByteArray Good(const QString& tag, const QString& flag = {}) {
    return ReleaseJson(tag, Prefix + tag + QStringLiteral(".zip"), GoodDigest, 10, flag);
}

void WriteFile(const QString& path, const QByteArray& content) {
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(content), content.size());
}

QByteArray ReadFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(missing)");
}

/// Feeds the benchmark with a PC whose speed is `speed` at 1x and falls with the resolution.
void Run(Benchmark& benchmark, double speed) {
    for (int i = 0; i < 200 && benchmark.GetState() == Benchmark::State::Running; ++i) {
        benchmark.AddSample(speed / benchmark.Resolution(), 60.0);
    }
}

} // namespace

class PlanetPortTests : public QObject {
    Q_OBJECT

private:
    /// A published version whose zip contains a new program and a new library.
    QByteArray Publish(const QTemporaryDir& dir, const QString& tag, bool corrupt = false) {
        const QDir root(dir.path());
        WriteFile(root.filePath(QStringLiteral("PlanetPort/") + Program), "new program");
        WriteFile(root.filePath(QStringLiteral("PlanetPort/plugins/new.dll")), "new library");
        QProcess zip;
        zip.setWorkingDirectory(dir.path());
#ifdef _WIN32
        zip.start(QStringLiteral("C:/Windows/System32/tar.exe"),
                  {QStringLiteral("-a"), QStringLiteral("-cf"), QStringLiteral("p.zip"),
                   QStringLiteral("PlanetPort")});
#else
        zip.start(QStringLiteral("zip"),
                  {QStringLiteral("-qr"), QStringLiteral("p.zip"), QStringLiteral("PlanetPort")});
#endif
        if (!zip.waitForFinished() || zip.exitCode() != 0) {
            qFatal("cannot create the test zip");
        }
        const QByteArray data = ReadFile(root.filePath(QStringLiteral("p.zip")));
        const QByteArray digest =
            QCryptographicHash::hash(corrupt ? data + "x" : data, QCryptographicHash::Sha256);
        return "[" +
               ReleaseJson(tag,
                           QUrl::fromLocalFile(root.filePath(QStringLiteral("p.zip"))).toString(),
                           QStringLiteral("sha256:") + QString::fromLatin1(digest.toHex()),
                           data.size()) +
               "]";
    }

    Updater::Options OptionsFor(const QTemporaryDir& release, const QString& install_dir,
                                const QByteArray& feed) {
        const QString path = QDir(release.path()).filePath(QStringLiteral("feed.json"));
        WriteFile(path, feed);
        return {.current = QVersionNumber(1, 0),
                .install_dir = install_dir,
                .feed = QUrl::fromLocalFile(path),
                .download_prefix = QStringLiteral("file:///")};
    }

private slots:
    void profilesAreRecognised() {
        for (const Profile profile :
             {Profile::Performance, Profile::Balanced, Profile::Quality, Profile::Maximum}) {
            ApplyValues(ValuesOf(profile));
            QCOMPARE(MatchProfile(CurrentValues()), profile);
        }
        Settings::values.texture_filter = Settings::TextureFilter::xBRZ;
        QCOMPARE(MatchProfile(CurrentValues()), Profile::Custom);
    }

    void perGameSettingsAreKept() {
        auto& resolution = Settings::values.resolution_factor;
        resolution.SetGlobal(false);
        resolution.SetValue(7);
        QVERIFY(GameOverridesGraphics());
        ApplyValues(ValuesOf(Profile::Quality));
        QCOMPARE(resolution.GetValue(), 7u);
        QCOMPARE(resolution.GetValue(true), 4u);
        resolution.SetGlobal(true);
        QVERIFY(!GameOverridesGraphics());
    }

    void hardwareChoice_data() {
        QTest::addColumn<QStringList>("vulkan");
        QTest::addColumn<QString>("gl");
        QTest::addColumn<bool>("use_vulkan");
        QTest::addColumn<uint>("device");
        QTest::addColumn<uint>("resolution");
        const auto s = [](const char* text) { return QString::fromLatin1(text); };
        QTest::newRow("nvidia") << QStringList{s("NVIDIA GeForce RTX 3060")}
                                << s("NVIDIA GeForce RTX 3060/PCIe/SSE2") << false << 0u << 4u;
        QTest::newRow("amd") << QStringList{s("AMD Radeon RX 6600")} << s("AMD Radeon RX 6600")
                             << true << 0u << 4u;
        QTest::newRow("intel") << QStringList{s("Intel(R) UHD Graphics 620")}
                               << s("Intel(R) UHD Graphics 620") << true << 0u << 2u;
        QTest::newRow("laptop with two cards")
            << QStringList{s("Intel(R) Iris(R) Xe Graphics"), s("NVIDIA GeForce RTX 4050")}
            << s("Intel(R) Iris(R) Xe Graphics") << true << 1u << 4u;
        QTest::newRow("no vulkan") << QStringList{} << s("Intel(R) HD Graphics 4000") << false
                                   << 0u << 2u;
        QTest::newRow("no card") << QStringList{} << s("GDI Generic") << false << 0u << 1u;
        QTest::newRow("software vulkan")
            << QStringList{s("Microsoft Basic Render Driver")} << QString{} << true << 0u << 1u;
        QTest::newRow("nothing") << QStringList{} << QString{} << false << 0u << 1u;
    }

    void hardwareChoice() {
        QFETCH(QStringList, vulkan);
        QFETCH(QString, gl);
        QFETCH(bool, use_vulkan);
        const auto choice = ChooseForHardware({vulkan.begin(), vulkan.end()}, gl);
        QCOMPARE(choice.api == Settings::GraphicsAPI::Vulkan, use_vulkan);
        QTEST(choice.physical_device, "device");
        QTEST(choice.resolution, "resolution");
    }

    void resolutionLimitFollowsTheScreen() {
        QCOMPARE(MaxResolutionForScreen(768), 4u);
        QCOMPARE(MaxResolutionForScreen(1080), 5u);
        QCOMPARE(MaxResolutionForScreen(2160), 9u);
        QCOMPARE(MaxResolutionForScreen(100), 2u);
    }

    void benchmarkPicksTheHighestResolutionWithMargin() {
        Benchmark benchmark(9);
        Run(benchmark, 6.0); // 6x -> 100%, 4x -> 150%
        QCOMPARE(benchmark.GetState(), Benchmark::State::Done);
        QCOMPARE(benchmark.Resolution(), 4u);
        QCOMPARE(benchmark.Steps().size(), std::size_t{5});
        QVERIFY(benchmark.FullSpeed());
    }

    void benchmarkOnFastAndSlowComputers() {
        Benchmark fast(5);
        Run(fast, 100.0);
        QCOMPARE(fast.Resolution(), 5u);
        QCOMPARE(fast.Progress(), fast.MaxSeconds());

        Benchmark slow(5);
        Run(slow, 0.7);
        QCOMPARE(slow.Resolution(), 1u);
        QCOMPARE(slow.Steps().size(), std::size_t{1});
        QVERIFY(!slow.FullSpeed());
    }

    void benchmarkUsesTheSlowestSecond() {
        Benchmark benchmark(2);
        for (const double speed : {0.1, 0.1, 5.0, 1.2, 5.0}) { // the first two are skipped
            benchmark.AddSample(speed, 60.0);
        }
        QCOMPARE(benchmark.GetState(), Benchmark::State::Done);
        QCOMPARE(benchmark.Steps().front().speed, 1.2);
    }

    void benchmarkStopsWhenNothingIsDrawn() {
        Benchmark benchmark(5);
        for (int i = 0; i < Benchmark::MaxEmptySamples; ++i) {
            QVERIFY(!benchmark.AddSample(20.0, 0.0));
        }
        QCOMPARE(benchmark.GetState(), Benchmark::State::NoFrames);
        QVERIFY(benchmark.Steps().empty());
    }

    void onlyWindowsReleasesAreUsed() {
        const QByteArray feed = "[" + Good(QStringLiteral("v9.0")) + "," +
                                Good(QStringLiteral("latest-android-windows")) + "," +
                                Good(QStringLiteral("windows-v1.2")) + "," +
                                Good(QStringLiteral("windows-v1.10")) + "," +
                                Good(QStringLiteral("windows-v3.0"), QStringLiteral("draft")) + "," +
                                Good(QStringLiteral("windows-v4.0"), QStringLiteral("prerelease")) +
                                "," + Good(QStringLiteral("windows-v5.0-beta")) + "]";
        const auto release = NewestRelease(feed, Prefix);
        QVERIFY(release);
        QCOMPARE(release->version, QVersionNumber(1, 10));
    }

    void unsafeReleasesAreRefused() {
        const QString tag = QStringLiteral("windows-v2.0");
        const QString url = Prefix + QStringLiteral("a.zip");
        const auto refused = [](const QByteArray& json) {
            return !NewestRelease("[" + json + "]", Prefix);
        };
        QVERIFY(!refused(ReleaseJson(tag, url, GoodDigest, 10)));
        QVERIFY(refused(ReleaseJson(tag, QStringLiteral("https://evil.example/a.zip"), GoodDigest, 10)));
        QVERIFY(refused(ReleaseJson(tag, url, QString{}, 10)));
        QVERIFY(refused(ReleaseJson(tag, url, GoodDigest, 0)));
        QVERIFY(refused(ReleaseJson(tag, url, GoodDigest, 5000000000LL)));
        QVERIFY(!NewestRelease("not json", Prefix));
    }

    void updateReplacesTheRunningProgram() {
        QTemporaryDir release, install;
        const QDir target(install.path());
        const QString program = target.filePath(Program);
        // A real program, running while it is replaced.
#ifdef _WIN32
        QVERIFY(QFile::copy(QStringLiteral("C:/Windows/System32/PING.EXE"), program));
        const QStringList arguments{QStringLiteral("-n"), QStringLiteral("60"),
                                    QStringLiteral("127.0.0.1")};
#else
        QVERIFY(QFile::copy(QFileInfo(QStringLiteral("/bin/sleep")).canonicalFilePath(), program));
        const QStringList arguments{QStringLiteral("60")};
#endif
        WriteFile(target.filePath(QStringLiteral("mio.txt")), "mine");
        QProcess running;
        running.start(program, arguments);
        QVERIFY(running.waitForStarted());

        Updater updater(OptionsFor(release, install.path(),
                                   Publish(release, QStringLiteral("windows-v1.1"))));
        QSignalSpy available(&updater, &Updater::Available);
        QSignalSpy ready(&updater, &Updater::Ready);
        QSignalSpy failed(&updater, &Updater::Failed);
        updater.Check();
        QVERIFY(available.wait());
        updater.Download();
        QVERIFY2(ready.wait(20000), failed.isEmpty() ? "timeout"
                                                     : qPrintable(failed[0][0].toString()));
        QString error;
        QVERIFY2(updater.Install(&error), qPrintable(error));
        QCOMPARE(running.state(), QProcess::Running);
        QCOMPARE(ReadFile(program), QByteArray("new program"));
        QCOMPARE(ReadFile(target.filePath(QStringLiteral("plugins/new.dll"))),
                 QByteArray("new library"));
        QCOMPARE(ReadFile(target.filePath(QStringLiteral("mio.txt"))), QByteArray("mine"));

        running.kill();
        running.waitForFinished();
        Updater::CleanUp(install.path());
        QCOMPARE(target.entryList(QDir::Files | QDir::Hidden).size(), 2);
        QCOMPARE(target.entryList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot),
                 QStringList{QStringLiteral("plugins")});
    }

    void failedInstallPutsEverythingBack() {
        QTemporaryDir release, install;
        const QDir target(install.path());
        WriteFile(target.filePath(Program), "old program");
        // A file where the new version needs a folder.
        WriteFile(target.filePath(QStringLiteral("plugins")), "in the way");
        Updater updater(OptionsFor(release, install.path(),
                                   Publish(release, QStringLiteral("windows-v1.1"))));
        QSignalSpy available(&updater, &Updater::Available);
        QSignalSpy ready(&updater, &Updater::Ready);
        updater.Check();
        QVERIFY(available.wait());
        updater.Download();
        QVERIFY(ready.wait(20000));
        QString error;
        QVERIFY(!updater.Install(&error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(ReadFile(target.filePath(Program)), QByteArray("old program"));
        QCOMPARE(target.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size(), 2);
    }

    void corruptDownloadIsRefused() {
        QTemporaryDir release, install;
        Updater updater(OptionsFor(release, install.path(),
                                   Publish(release, QStringLiteral("windows-v1.1"), true)));
        QSignalSpy available(&updater, &Updater::Available);
        QSignalSpy failed(&updater, &Updater::Failed);
        updater.Check();
        QVERIFY(available.wait());
        updater.Download();
        QVERIFY(failed.wait(20000));
        QCOMPARE(updater.GetState(), Updater::State::Idle);
        QVERIFY(QDir(install.path()).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot));
    }

    void sameVersionIsUpToDate() {
        QTemporaryDir release, install;
        Updater updater(OptionsFor(release, install.path(),
                                   "[" + ReleaseJson(QStringLiteral("windows-v1.0.0"),
                                                     QStringLiteral("file:///a.zip"), GoodDigest,
                                                     10) + "]"));
        QSignalSpy up_to_date(&updater, &Updater::UpToDate);
        updater.Check();
        QVERIFY(up_to_date.wait());
        QVERIFY(!updater.Found());
    }

    void requestLimitIsExplained_data() {
        QTest::addColumn<QByteArray>("answer");
        QTest::addColumn<bool>("limited");
        QTest::newRow("limit") << QByteArray("403 Forbidden\r\nX-RateLimit-Remaining: 0") << true;
        QTest::newRow("too fast") << QByteArray("403 Forbidden\r\nRetry-After: 60") << true;
        QTest::newRow("refused") << QByteArray("403 Forbidden\r\nX-RateLimit-Remaining: 9")
                                 << false;
    }

    void requestLimitIsExplained() {
        QFETCH(QByteArray, answer);
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            QTcpSocket* socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket, answer] {
                socket->write("HTTP/1.1 " + answer + "\r\nContent-Length: 0\r\n\r\n");
            });
        });
        QTemporaryDir install;
        const QUrl feed(QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort()));
        Updater updater(
            {.current = QVersionNumber(1, 0), .install_dir = install.path(), .feed = feed});
        QSignalSpy failed(&updater, &Updater::Failed);
        updater.Check();
        QVERIFY(failed.wait());
        QTEST(failed[0][0].toString() == Updater::RateLimitMessage(), "limited");
    }

    /// The real address, with the TLS library that is shipped with the program.
    void gitHubAnswers() {
        if (!qEnvironmentVariableIsSet("PLANETPORT_TEST_NETWORK")) {
            QSKIP("set PLANETPORT_TEST_NETWORK to run it");
        }
        QTemporaryDir install;
        Updater updater({.current = QVersionNumber(9999, 0), .install_dir = install.path()});
        QSignalSpy up_to_date(&updater, &Updater::UpToDate);
        QSignalSpy failed(&updater, &Updater::Failed);
        updater.Check();
        QTRY_VERIFY_WITH_TIMEOUT(!up_to_date.isEmpty() || !failed.isEmpty(), 40000);
        // The limit is shared by all the machines behind an address, such as GitHub's own runners.
        // That answer too comes from GitHub, over the same HTTPS connection.
        if (!failed.isEmpty() && failed[0][0].toString() == Updater::RateLimitMessage()) {
            qInfo("GitHub answered that the request limit was reached");
            return;
        }
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed[0][0].toString()));
    }
};

QTEST_GUILESS_MAIN(PlanetPortTests)
#include "test_planetport.moc"
