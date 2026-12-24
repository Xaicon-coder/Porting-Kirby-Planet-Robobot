// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
//
// Automatic updates for Windows. The only source is the published releases of this repository
// tagged "windows-vX.Y": the iPhone releases ("vX.Y") and the test builds are ignored.

#pragma once

#include <memory>
#include <optional>
#include <QByteArray>
#include <QCryptographicHash>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVersionNumber>

class QNetworkReply;

namespace PlanetPort {

struct Release {
    QVersionNumber version;
    QUrl page;
    QUrl download;
    QByteArray sha256;
    qint64 size;
};

/// Newest usable release in an answer of GitHub's "list releases" API. Downloads outside
/// download_prefix are refused.
std::optional<Release> NewestRelease(const QByteArray& json, const QString& download_prefix);

class Updater : public QObject {
    Q_OBJECT

public:
    enum class State { Idle, Checking, Downloading, Extracting, Ready };

    struct Options {
        QVersionNumber current;
        QString install_dir;
        QUrl feed = QUrl(QStringLiteral("https://api.github.com/repos/Xaicon-coder/"
                                        "Porting-Kirby-Planet-Robobot/releases?per_page=100"));
        QString download_prefix = QStringLiteral("https://github.com/Xaicon-coder/"
                                                 "Porting-Kirby-Planet-Robobot/releases/download/");
    };

    explicit Updater(Options options, QObject* parent = nullptr);
    ~Updater() override;

    State GetState() const {
        return state;
    }
    const std::optional<Release>& Found() const {
        return release;
    }

    /// Looks for a newer version. Ends with UpToDate, Available or Failed.
    void Check();
    /// Downloads and unpacks the version found. Ends with Ready or Failed.
    void Download();
    /// Replaces the program with the unpacked version. Files in use are renamed, not overwritten;
    /// if one cannot be replaced everything is put back.
    bool Install(QString* error);

    /// GitHub answers 60 requests an hour for each network address.
    static QString RateLimitMessage();

    /// Deletes what the previous update left behind.
    static void CleanUp(const QString& install_dir);

signals:
    void UpToDate();
    void Available();
    void Progress(int percent);
    void Ready();
    void Failed(const QString& message);

private:
    QNetworkReply* Get(const QUrl& url);
    void Fail(const QString& message);
    void Extract();
    QString WorkDir() const;

    Options options;
    QNetworkAccessManager network;
    std::optional<Release> release;
    State state = State::Idle;
    QFile file;
    QCryptographicHash hash{QCryptographicHash::Sha256};
};

} // namespace PlanetPort
