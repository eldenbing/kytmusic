#include "DownloadManager.h"

#include "ArtworkCache.h"
#include "auth/AuthManager.h"
#include "kytmusic.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace KytMusic {

namespace {

QString resolveYtDlpExecutable(const QString &configuredPath)
{
#ifdef Q_OS_WIN
    const QString trimmed = configuredPath.trimmed();
    if (trimmed.isEmpty()
        || trimmed.compare(QStringLiteral("yt-dlp"), Qt::CaseInsensitive) == 0
        || trimmed.compare(QStringLiteral("yt-dlp.exe"), Qt::CaseInsensitive) == 0) {
        const QString bundled = QDir(QCoreApplication::applicationDirPath())
                                    .filePath(QStringLiteral("yt-dlp.exe"));
        if (QFileInfo::exists(bundled)) {
            return bundled;
        }
        return QStringLiteral("yt-dlp.exe");
    }
    return trimmed;
#else
    return configuredPath;
#endif
}

void configureProcessForPlatform(QProcess *proc)
{
#ifdef Q_OS_WIN
    if (proc) {
        proc->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
            args->flags |= CREATE_NO_WINDOW;
        });
    }
#else
    Q_UNUSED(proc);
#endif
}

QString defaultDownloadsPath()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    }
    return QDir(base).filePath(QStringLiteral("KytMusic"));
}

TrackItem trackItemFromVariant(const QVariantMap &map)
{
    TrackItem t;
    t.videoId = map.value(QStringLiteral("videoId")).toString().trimmed();
    t.title = map.value(QStringLiteral("title")).toString();
    t.durationSeconds = map.value(QStringLiteral("durationSeconds")).toInt();
    t.durationText = map.value(QStringLiteral("durationText")).toString();
    t.thumbnailUrl = map.value(QStringLiteral("thumbnailUrl")).toString();
    t.isExplicit = map.value(QStringLiteral("isExplicit")).toBool();
    t.isVideo = map.value(QStringLiteral("isVideo")).toBool();
    t.likeStatus = map.value(QStringLiteral("likeStatus")).toString();
    if (t.likeStatus.isEmpty()) {
        t.likeStatus = QStringLiteral("INDIFFERENT");
    }
    t.playlistId = map.value(QStringLiteral("playlistId")).toString();
    t.album.title = map.value(QStringLiteral("albumTitle")).toString();
    t.album.browseId = map.value(QStringLiteral("albumBrowseId")).toString();

    const QVariantList artistList = map.value(QStringLiteral("artists")).toList();
    for (const auto &v : artistList) {
        const QVariantMap am = v.toMap();
        t.artists.append(ArtistRef{
            am.value(QStringLiteral("name")).toString(),
            am.value(QStringLiteral("browseId")).toString(),
        });
    }
    if (t.artists.isEmpty()) {
        const QString display = map.value(QStringLiteral("artistDisplay")).toString();
        if (!display.isEmpty()) {
            t.artists.append(ArtistRef{display, map.value(QStringLiteral("primaryArtistBrowseId")).toString()});
        }
    }
    return t;
}

} // namespace

DownloadManager::DownloadManager(CacheDatabase *db,
                                 AuthManager *auth,
                                 ArtworkCache *artwork,
                                 QObject *parent)
    : QObject(parent)
    , m_db(db)
    , m_auth(auth)
    , m_artwork(artwork)
{
    loadExistingDownloads();
}

DownloadManager::~DownloadManager()
{
    if (m_activeProcess) {
        m_activeProcess->disconnect(this);
        m_activeProcess->kill();
        m_activeProcess->waitForFinished(1000);
        delete m_activeProcess;
        m_activeProcess = nullptr;
    }
}

void DownloadManager::loadExistingDownloads()
{
    m_records.clear();
    m_progress.clear();
    if (!m_db) {
        return;
    }
    const QList<DownloadedTrack> list = m_db->allDownloads();
    for (DownloadedTrack d : list) {
        if (d.status == QLatin1String("completed")) {
            if (d.filePath.isEmpty() || !QFileInfo::exists(d.filePath)) {
                m_db->removeDownload(d.videoId);
                continue;
            }
            m_progress.insert(d.videoId, 1.0);
        } else if (d.status == QLatin1String("downloading") || d.status == QLatin1String("queued")) {
            d.status = QStringLiteral("failed");
            d.errorMessage = QStringLiteral("Interrupted");
            m_db->upsertDownload(d);
        }
        m_records.insert(d.videoId, d);
    }
}

QString DownloadManager::downloadsDirectory() const
{
    const QString configured = KytMusicSettings::self()->downloadsDirectory().trimmed();
    return configured.isEmpty() ? defaultDownloadsPath() : configured;
}

QString DownloadManager::ensureDownloadsDirExists() const
{
    const QString dirPath = downloadsDirectory();
    QDir().mkpath(dirPath);
    return dirPath;
}

int DownloadManager::activeCount() const
{
    return m_pendingQueue.size() + (m_activeVideoId.isEmpty() ? 0 : 1);
}

int DownloadManager::downloadedCount() const
{
    int count = 0;
    for (const auto &d : m_records) {
        if (d.status == QLatin1String("completed") && QFileInfo::exists(d.filePath)) {
            ++count;
        }
    }
    return count;
}

QString DownloadManager::totalDownloadsSize() const
{
    qint64 total = 0;
    for (const auto &d : m_records) {
        if (d.status == QLatin1String("completed")) {
            total += qMax<qint64>(0, d.fileSizeBytes);
        }
    }
    return QLocale().formattedDataSize(total);
}

QString DownloadManager::statusFor(const QString &videoId) const
{
    if (videoId.isEmpty() || !m_records.contains(videoId)) {
        return {};
    }
    const auto &rec = m_records.value(videoId);
    if (rec.status == QLatin1String("completed") && !QFileInfo::exists(rec.filePath)) {
        return {};
    }
    return rec.status;
}

double DownloadManager::progressFor(const QString &videoId) const
{
    if (videoId.isEmpty()) {
        return 0.0;
    }
    return m_progress.value(videoId, statusFor(videoId) == QLatin1String("completed") ? 1.0 : 0.0);
}

bool DownloadManager::isDownloaded(const QString &videoId) const
{
    return !localFilePath(videoId).isEmpty();
}

QString DownloadManager::localFilePath(const QString &videoId) const
{
    if (videoId.isEmpty() || !m_records.contains(videoId)) {
        return {};
    }
    const auto &rec = m_records.value(videoId);
    if (rec.status == QLatin1String("completed") && !rec.filePath.isEmpty() && QFileInfo::exists(rec.filePath)) {
        return rec.filePath;
    }
    return {};
}

QList<TrackItem> DownloadManager::completedTracks() const
{
    QList<DownloadedTrack> sorted;
    for (const auto &d : m_records) {
        if (d.status == QLatin1String("completed")
            && !d.filePath.isEmpty()
            && QFileInfo::exists(d.filePath)
            && d.track.isValid()) {
            sorted.append(d);
        }
    }
    std::sort(sorted.begin(), sorted.end(), [](const DownloadedTrack &a, const DownloadedTrack &b) {
        return a.downloadedAt > b.downloadedAt;
    });

    QList<TrackItem> out;
    out.reserve(sorted.size());
    for (const auto &d : sorted) {
        out.append(d.track);
    }
    return out;
}

void DownloadManager::downloadTrack(const QVariantMap &trackMap)
{
    const TrackItem track = trackItemFromVariant(trackMap);
    downloadTrackItem(track);
}

void DownloadManager::downloadTrackItem(const TrackItem &track)
{
    if (!track.isValid()) {
        return;
    }
    if (isDownloaded(track.videoId)) {
        emit downloadToastRequested(QStringLiteral("\"%1\" is already downloaded").arg(track.title));
        return;
    }
    if (m_activeVideoId == track.videoId || m_pendingQueue.contains(track.videoId)) {
        return;
    }

    DownloadedTrack rec;
    rec.videoId = track.videoId;
    rec.track = track;
    rec.status = QStringLiteral("queued");
    rec.downloadedAt = QDateTime::currentSecsSinceEpoch();
    m_records.insert(track.videoId, rec);
    m_progress.insert(track.videoId, 0.0);
    if (m_db) {
        m_db->upsertDownload(rec);
    }
    m_pendingQueue.append(track.videoId);

    ++m_revision;
    emit downloadsChanged();
    emit downloadToastRequested(QStringLiteral("Queued download: \"%1\"").arg(track.title));

    if (m_artwork && !track.thumbnailUrl.isEmpty()) {
        const QString thumbUrl = ArtworkCache::upgradeArtworkUrl(track.thumbnailUrl, 600);
        const QString vid = track.videoId;
        const QPointer<DownloadManager> self(this);
        m_artwork->fetchArtwork(thumbUrl, [self, vid](const QImage &, const QString &localPath, const QColor &) {
            if (!self || localPath.isEmpty() || !self->m_records.contains(vid)) {
                return;
            }
            self->m_records[vid].artworkPath = localPath;
            if (self->m_db) {
                self->m_db->upsertDownload(self->m_records.value(vid));
            }
        });
    }

    pumpQueue();
}

void DownloadManager::downloadTracks(const QList<TrackItem> &tracks)
{
    int queuedCount = 0;
    for (const auto &track : tracks) {
        if (!track.isValid() || isDownloaded(track.videoId)
            || m_activeVideoId == track.videoId || m_pendingQueue.contains(track.videoId)) {
            continue;
        }
        DownloadedTrack rec;
        rec.videoId = track.videoId;
        rec.track = track;
        rec.status = QStringLiteral("queued");
        rec.downloadedAt = QDateTime::currentSecsSinceEpoch();
        m_records.insert(track.videoId, rec);
        m_progress.insert(track.videoId, 0.0);
        if (m_db) {
            m_db->upsertDownload(rec);
        }
        m_pendingQueue.append(track.videoId);
        ++queuedCount;
    }

    if (queuedCount > 0) {
        ++m_revision;
        emit downloadsChanged();
        emit downloadToastRequested(QStringLiteral("Queued %1 track(s) for offline download").arg(queuedCount));
        pumpQueue();
    } else {
        emit downloadToastRequested(QStringLiteral("All tracks are already downloaded"));
    }
}

void DownloadManager::removeDownload(const QString &videoId)
{
    const QString clean = videoId.trimmed();
    if (clean.isEmpty()) {
        return;
    }
    m_pendingQueue.removeAll(clean);
    if (m_activeVideoId == clean && m_activeProcess) {
        m_activeProcess->disconnect(this);
        m_activeProcess->kill();
        m_activeProcess->deleteLater();
        m_activeProcess = nullptr;
        m_activeVideoId.clear();
        m_activeStdoutBuf.clear();
        m_activePrintedPath.clear();
    }

    QString title;
    if (m_records.contains(clean)) {
        const auto rec = m_records.take(clean);
        title = rec.track.title;
        if (!rec.filePath.isEmpty() && QFileInfo::exists(rec.filePath)) {
            QFile::remove(rec.filePath);
        }
    }
    m_progress.remove(clean);
    if (m_db) {
        m_db->removeDownload(clean);
    }
    ++m_revision;
    emit downloadsChanged();
    emit downloadToastRequested(title.isEmpty()
                                    ? QStringLiteral("Removed download")
                                    : QStringLiteral("Removed download \"%1\"").arg(title));
    pumpQueue();
}

void DownloadManager::clearAllDownloads()
{
    m_pendingQueue.clear();
    if (m_activeProcess) {
        m_activeProcess->disconnect(this);
        m_activeProcess->kill();
        m_activeProcess->deleteLater();
        m_activeProcess = nullptr;
        m_activeVideoId.clear();
        m_activeStdoutBuf.clear();
        m_activePrintedPath.clear();
    }
    for (const auto &rec : std::as_const(m_records)) {
        if (!rec.filePath.isEmpty() && QFileInfo::exists(rec.filePath)) {
            QFile::remove(rec.filePath);
        }
    }
    m_records.clear();
    m_progress.clear();
    if (m_db) {
        m_db->clearDownloads();
    }
    ++m_revision;
    emit downloadsChanged();
    emit downloadToastRequested(QStringLiteral("Cleared all offline downloads"));
}

void DownloadManager::setDownloadsDirectory(const QString &path)
{
    QString clean = path.trimmed();
    if (clean.startsWith(QStringLiteral("file://"))) {
        clean = QUrl(clean).toLocalFile();
    }
    if (clean.isEmpty()) {
        return;
    }
    QDir().mkpath(clean);
    KytMusicSettings::self()->setDownloadsDirectory(clean);
    KytMusicSettings::self()->save();
    emit downloadsDirectoryChanged();
    emit downloadToastRequested(QStringLiteral("Downloads folder set to %1").arg(clean));
}

void DownloadManager::resetDownloadsDirectory()
{
    KytMusicSettings::self()->setDownloadsDirectory(QString());
    KytMusicSettings::self()->save();
    emit downloadsDirectoryChanged();
}

void DownloadManager::pumpQueue()
{
    if (m_activeProcess || m_pendingQueue.isEmpty()) {
        return;
    }

    const QString vid = m_pendingQueue.takeFirst();
    if (!m_records.contains(vid)) {
        pumpQueue();
        return;
    }

    m_activeVideoId = vid;
    m_activeStdoutBuf.clear();
    m_activePrintedPath.clear();
    m_records[vid].status = QStringLiteral("downloading");
    m_records[vid].errorMessage.clear();
    m_progress[vid] = 0.0;
    if (m_db) {
        m_db->upsertDownload(m_records.value(vid));
    }
    ++m_revision;
    emit downloadsChanged();

    const QString outDir = ensureDownloadsDirExists();
    const QString outTemplate = QDir(outDir).filePath(QStringLiteral("%1.%(ext)s").arg(vid));

    const auto *settings = KytMusicSettings::self();
    const QString exe = resolveYtDlpExecutable(settings->ytDlpPath());

    QString formatSpec = QStringLiteral("bestaudio[acodec^=opus]/bestaudio[ext=m4a]/bestaudio/best");
    if (settings->audioQuality() == QStringLiteral("aac")) {
        formatSpec = QStringLiteral("bestaudio[ext=m4a]/bestaudio[acodec^=mp4a]/bestaudio/best");
    } else if (settings->audioQuality() == QStringLiteral("low")) {
        formatSpec = QStringLiteral("worstaudio[abr>=48]/bestaudio[abr<=96]/bestaudio/best");
    }

    QStringList args{
        QStringLiteral("--no-playlist"),
        QStringLiteral("--newline"),
        QStringLiteral("--progress"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("--no-cache-dir"),
        QStringLiteral("-f"), formatSpec,
        QStringLiteral("-o"), outTemplate,
        QStringLiteral("--print"), QStringLiteral("after_move:filepath"),
    };

    if (qEnvironmentVariableIsSet("SSL_CERT_FILE")) {
        args << QStringLiteral("--compat-options") << QStringLiteral("no-certifi");
    }

    const bool allowCookies = !(m_auth && m_auth->isAnonymousMode());
    if (allowCookies) {
        if (m_auth && !m_auth->cookieJarPath().isEmpty()) {
            args << QStringLiteral("--cookies") << m_auth->cookieJarPath();
        } else if (!settings->browserCookiesSource().isEmpty()) {
            args << QStringLiteral("--cookies-from-browser") << settings->browserCookiesSource();
        }
    }

    args << QStringLiteral("https://www.youtube.com/watch?v=%1").arg(vid);

    auto *proc = new QProcess(this);
    m_activeProcess = proc;
    configureProcessForPlatform(proc);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, vid]() {
        m_activeStdoutBuf.append(QString::fromUtf8(proc->readAllStandardOutput()));
        static const QRegularExpression progRe(QStringLiteral(R"(\[download\]\s+(\d+(?:\.\d+)?)%)"));
        qsizetype newlinePos = -1;
        bool updated = false;
        while ((newlinePos = m_activeStdoutBuf.indexOf(QLatin1Char('\n'))) >= 0) {
            const QString line = m_activeStdoutBuf.left(newlinePos).trimmed();
            m_activeStdoutBuf.remove(0, newlinePos + 1);
            if (line.isEmpty()) {
                continue;
            }
            const QRegularExpressionMatch m = progRe.match(line);
            if (m.hasMatch()) {
                const double pct = qBound(0.0, m.captured(1).toDouble() / 100.0, 0.99);
                if (qAbs(pct - m_progress.value(vid, -1.0)) >= 0.02) {
                    m_progress[vid] = pct;
                    updated = true;
                }
            } else if (!line.startsWith(QLatin1Char('[')) && QFileInfo::exists(line)) {
                m_activePrintedPath = line;
            }
        }
        if (updated) {
            ++m_revision;
            emit downloadsChanged();
        }
    });

    connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
        const QString errText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        const QString remOut = (m_activeStdoutBuf + QString::fromUtf8(proc->readAllStandardOutput())).trimmed();
        if (!remOut.isEmpty()) {
            const QStringList lines = remOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            for (const QString &l : lines) {
                const QString trimmedLine = l.trimmed();
                if (!trimmedLine.startsWith(QLatin1Char('[')) && QFileInfo::exists(trimmedLine)) {
                    m_activePrintedPath = trimmedLine;
                }
            }
        }
        proc->deleteLater();
        m_activeProcess = nullptr;
        finishActiveDownload(exitStatus == QProcess::NormalExit ? exitCode : -1, errText);
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart && proc == m_activeProcess) {
            proc->deleteLater();
            m_activeProcess = nullptr;
            finishActiveDownload(-1, QStringLiteral("Failed to start yt-dlp executable"));
        }
    });

    proc->start(exe, args);
}

QString DownloadManager::findDownloadedFileForId(const QString &videoId) const
{
    if (!m_activePrintedPath.isEmpty() && QFileInfo::exists(m_activePrintedPath)) {
        return m_activePrintedPath;
    }
    const QDir dir(downloadsDirectory());
    const QFileInfoList candidates = dir.entryInfoList(
        {QStringLiteral("%1.*").arg(videoId)}, QDir::Files, QDir::Size);
    for (const QFileInfo &fi : candidates) {
        const QString ext = fi.suffix().toLower();
        if (ext != QLatin1String("part") && ext != QLatin1String("ytdl")) {
            return fi.absoluteFilePath();
        }
    }
    return {};
}

void DownloadManager::finishActiveDownload(int exitCode, const QString &errorMsg)
{
    const QString vid = m_activeVideoId;
    m_activeVideoId.clear();

    if (!vid.isEmpty() && m_records.contains(vid)) {
        DownloadedTrack rec = m_records.value(vid);
        const QString path = (exitCode == 0) ? findDownloadedFileForId(vid) : QString();
        if (!path.isEmpty() && QFileInfo::exists(path)) {
            rec.status = QStringLiteral("completed");
            rec.filePath = path;
            rec.fileSizeBytes = QFileInfo(path).size();
            rec.errorMessage.clear();
            rec.downloadedAt = QDateTime::currentSecsSinceEpoch();
            m_progress[vid] = 1.0;
            emit downloadToastRequested(QStringLiteral("Downloaded \"%1\"").arg(rec.track.title));
        } else {
            rec.status = QStringLiteral("failed");
            rec.errorMessage = errorMsg.isEmpty() ? QStringLiteral("Download failed") : errorMsg;
            m_progress[vid] = 0.0;
            emit downloadToastRequested(QStringLiteral("Download failed: %1").arg(rec.track.title));
        }
        m_records.insert(vid, rec);
        if (m_db) {
            m_db->upsertDownload(rec);
        }
        ++m_revision;
        emit downloadsChanged();
    }

    m_activeStdoutBuf.clear();
    m_activePrintedPath.clear();
    pumpQueue();
}

} // namespace KytMusic
