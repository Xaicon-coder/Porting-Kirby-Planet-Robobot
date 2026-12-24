// PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.

#include <vector>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include "citra_qt/planetport/updater.h"

namespace PlanetPort {

namespace {

constexpr qint64 MaxDownloadSize = 1024LL * 1024 * 1024;
constexpr int TransferTimeoutMs = 30000;
const QString AssetName = QStringLiteral("PlanetPort-windows.zip");
const QString PackageFolder = QStringLiteral("PlanetPort");
const QString WorkFolder = QStringLiteral(".planetport-aggiornamento");
const QString OldSuffix = QStringLiteral(".planetport-old");
#ifdef _WIN32
const QString Program = QStringLiteral("PlanetPort.exe");
#else
const QString Program = QStringLiteral("PlanetPort");
#endif

} // namespace

std::optional<Release> NewestRelease(const QByteArray& json, const QString& download_prefix) {
    static const QRegularExpression tag_format{
        QStringLiteral("\\Awindows-v([0-9]{1,4}(?:\\.[0-9]{1,4}){1,2})\\z")};
    static const QRegularExpression digest_format{QStringLiteral("\\Asha256:([0-9a-f]{64})\\z")};

    std::optional<Release> newest;
    for (const QJsonValue value : QJsonDocument::fromJson(json).array()) {
        const QJsonObject object = value.toObject();
        const auto tag = tag_format.match(object[QStringLiteral("tag_name")].toString());
        if (!tag.hasMatch() || object[QStringLiteral("draft")].toBool() ||
            object[QStringLiteral("prerelease")].toBool()) {
            continue;
        }
        const auto version = QVersionNumber::fromString(tag.captured(1)).normalized();
        if (newest && version <= newest->version) {
            continue;
        }
        for (const QJsonValue asset_value : object[QStringLiteral("assets")].toArray()) {
            const QJsonObject asset = asset_value.toObject();
            const QString url = asset[QStringLiteral("browser_download_url")].toString();
            const auto digest = digest_format.match(asset[QStringLiteral("digest")].toString());
            const auto size = static_cast<qint64>(asset[QStringLiteral("size")].toDouble());
            if (asset[QStringLiteral("name")].toString() != AssetName || !digest.hasMatch() ||
                !url.startsWith(download_prefix) || size <= 0 || size > MaxDownloadSize) {
                continue;
            }
            newest = Release{.version = version,
                             .page = QUrl(object[QStringLiteral("html_url")].toString()),
                             .download = QUrl(url),
                             .sha256 = QByteArray::fromHex(digest.captured(1).toLatin1()),
                             .size = size};
        }
    }
    return newest;
}

Updater::Updater(Options options_, QObject* parent)
    : QObject(parent), options(std::move(options_)) {
    options.current = options.current.normalized();
}

Updater::~Updater() = default;

QString Updater::WorkDir() const {
    // Next to the program: moving the new files into place is then only a matter of renaming.
    return QDir(options.install_dir).filePath(WorkFolder);
}

QNetworkReply* Updater::Get(const QUrl& url) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("PlanetPort"));
    request.setTransferTimeout(TransferTimeoutMs);
    return network.get(request);
}

void Updater::Fail(const QString& message) {
    state = State::Idle;
    file.close();
    QDir(WorkDir()).removeRecursively();
    emit Failed(message);
}

void Updater::Check() {
    if (state != State::Idle) {
        return;
    }
    state = State::Checking;
    QNetworkReply* reply = Get(options.feed);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 429 ||
            (status == 403 && (reply->rawHeader("x-ratelimit-remaining") == QByteArray("0") ||
                               reply->hasRawHeader("retry-after")))) {
            Fail(RateLimitMessage());
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            Fail(tr("Non riesco a contattare GitHub: %1").arg(reply->errorString()));
            return;
        }
        release = NewestRelease(reply->readAll(), options.download_prefix);
        state = State::Idle;
        if (release && release->version > options.current) {
            emit Available();
        } else {
            release.reset();
            emit UpToDate();
        }
    });
}

void Updater::Download() {
    if (state != State::Idle || !release) {
        return;
    }
    state = State::Downloading;
    QDir(WorkDir()).removeRecursively();
    file.setFileName(QDir(WorkDir()).filePath(AssetName));
    if (!QDir().mkpath(WorkDir()) || !file.open(QIODevice::WriteOnly)) {
        Fail(tr("Non posso scrivere nella cartella di PlanetPort. Scarica la nuova versione dalla "
                "pagina del progetto oppure sposta il programma in una cartella tua."));
        return;
    }
    hash.reset();

    QNetworkReply* reply = Get(release->download);
    const auto receive = [this, reply] {
        const QByteArray data = reply->readAll();
        hash.addData(data);
        if (file.write(data) != data.size() || file.size() > release->size) {
            reply->abort();
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, receive);
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64) {
        emit Progress(static_cast<int>(received * 100 / release->size));
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, receive] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            Fail(tr("Download interrotto: %1").arg(reply->errorString()));
            return;
        }
        receive();
        const bool written = file.flush() && file.size() == release->size;
        file.close();
        if (!written || hash.result() != release->sha256) {
            Fail(tr("Il file scaricato è incompleto o diverso da quello pubblicato."));
            return;
        }
        Extract();
    });
}

void Updater::Extract() {
    state = State::Extracting;
    auto* process = new QProcess(this);
    process->setWorkingDirectory(WorkDir());
#ifdef _WIN32
    // Part of Windows since Windows 10 version 1803. Full path: another "tar" may be in PATH.
    const QString tool = QDir(qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows")))
                             .filePath(QStringLiteral("System32/tar.exe"));
    const QStringList arguments{QStringLiteral("-xf"), AssetName};
#else
    const QString tool = QStringLiteral("unzip");
    const QStringList arguments{QStringLiteral("-q"), AssetName};
#endif
    const auto finish = [this, process](bool ok) {
        process->disconnect(this);
        process->deleteLater();
        QFile::remove(QDir(WorkDir()).filePath(AssetName));
        if (!ok || !QFileInfo(QDir(WorkDir()).filePath(PackageFolder + QLatin1Char('/') + Program))
                        .isFile()) {
            Fail(tr("Non riesco a estrarre l'aggiornamento."));
            return;
        }
        state = State::Ready;
        emit Ready();
    };
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finish(false);
        }
    });
    connect(process, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit && code == 0);
    });
    process->start(tool, arguments);
}

bool Updater::Install(QString* error) {
    if (state != State::Ready) {
        *error = tr("Non c'è un aggiornamento pronto.");
        return false;
    }
    const QDir source(QDir(WorkDir()).filePath(PackageFolder));
    const QDir target(options.install_dir);

    struct Moved {
        QString path;
        bool replaced;
    };
    std::vector<Moved> moved;
    QString failed;
    QDirIterator it(source.path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext() && failed.isEmpty()) {
        const QString relative = source.relativeFilePath(it.next());
        const QString path = target.filePath(relative);
        const QString old = path + OldSuffix;
        target.mkpath(QFileInfo(relative).path());
        QFile::remove(old);
        // Windows does not let a running program be overwritten, but it lets it be renamed.
        const bool replaced = QFile::exists(path);
        if (replaced && !QFile::rename(path, old)) {
            failed = relative;
        } else if (!QFile::rename(source.filePath(relative), path)) {
            failed = relative;
            if (replaced) {
                QFile::rename(old, path);
            }
        } else {
            moved.push_back({path, replaced});
        }
    }

    if (!failed.isEmpty()) {
        for (auto step = moved.rbegin(); step != moved.rend(); ++step) {
            QFile::remove(step->path);
            if (step->replaced) {
                QFile::rename(step->path + OldSuffix, step->path);
            }
        }
        *error = tr("Non riesco a sostituire %1. PlanetPort è rimasto alla versione di prima.")
                     .arg(failed);
    }
    QDir(WorkDir()).removeRecursively();
    state = State::Idle;
    return failed.isEmpty();
}

QString Updater::RateLimitMessage() {
    return tr("GitHub ha ricevuto troppe richieste da questa rete. Riprova tra un'ora.");
}

void Updater::CleanUp(const QString& install_dir) {
    QStringList old;
    QDirIterator it(install_dir, {QLatin1Char('*') + OldSuffix}, QDir::Files | QDir::Hidden,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        old.push_back(it.next());
    }
    for (const QString& path : old) {
        QFile::remove(path);
    }
    QDir(QDir(install_dir).filePath(WorkFolder)).removeRecursively();
}

} // namespace PlanetPort
