#include "StreamResolver.h"

#include "auth/AuthManager.h"
#include "kytmusic.h"
#include "ytm/InnertubeParser.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <limits>

#ifdef Q_OS_WIN
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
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

constexpr qint64 kStreamTtlSeconds = 4 * 3600;
constexpr int kMaxTier = static_cast<int>(StreamResolver::ResolveTier::AuthedDefault);
constexpr int kResolveTimeoutMs = 15000;
constexpr int kMaxStreamCacheEntries = 100;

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

void extractHeaders(const QJsonObject &obj, ResolvedStream &stream)
{
    const QJsonObject hdrs = obj.value(QStringLiteral("http_headers")).toObject();
    if (hdrs.isEmpty()) {
        return;
    }
    for (auto it = hdrs.begin(); it != hdrs.end(); ++it) {
        const QString key = it.key();
        const QString val = it.value().toString();
        if (val.isEmpty()) {
            continue;
        }
        stream.httpHeaders.insert(key, val);
        if (key.compare(QStringLiteral("User-Agent"), Qt::CaseInsensitive) == 0 && stream.userAgent.isEmpty()) {
            stream.userAgent = val;
        }
    }
}

qint64 extractAvailableAt(const QJsonObject &obj)
{
    const QJsonValue val = obj.value(QStringLiteral("available_at"));
    if (val.isDouble()) {
        return static_cast<qint64>(val.toDouble(0.0));
    }
    return 0;
}

int extractBitrateKbps(const QJsonObject &fmt)
{
    const double abr = fmt.value(QStringLiteral("abr")).toDouble(0.0);
    if (abr > 0.0) {
        return qRound(abr);
    }
    return qRound(fmt.value(QStringLiteral("tbr")).toDouble(0.0));
}

bool isReadyAt(const QJsonObject &fmt, qint64 nowEpoch)
{
    const qint64 avail = extractAvailableAt(fmt);
    return avail <= 0 || avail <= nowEpoch + 1;
}

QString formatPreferenceSpec(const QString &audioQuality, bool httpsOnly)
{
    const QString protoFilter = httpsOnly ? QStringLiteral("[protocol=https]") : QString();
    if (audioQuality == QStringLiteral("low")) {
        return QStringLiteral("worstaudio%1[abr>=48]/bestaudio%1[abr<=96]/bestaudio/best").arg(protoFilter);
    }
    if (audioQuality == QStringLiteral("aac")) {
        return QStringLiteral("bestaudio%1[acodec^=mp4a]/bestaudio%1/bestaudio/best").arg(protoFilter);
    }
    if (audioQuality == QStringLiteral("high")) {
        return httpsOnly
                   ? QStringLiteral("bestaudio[protocol=https][acodec^=opus]/bestaudio[protocol=https]/bestaudio/best")
                   : QStringLiteral("bestaudio[acodec^=opus]/bestaudio/best");
    }
    return QStringLiteral("bestaudio%1/bestaudio/best").arg(protoFilter);
}

struct FormatCandidate {
    QJsonObject obj;
    QString url;
    QString formatId;
    QString protocol;
    QString acodec;
    int height = 0;
    int abr = 0;
    int tbr = 0;
    qint64 availableAt = 0;
    bool readyNow = false;
    bool isHttps = false;
    bool isHls = false;
    bool isAudioOnly = false;
    bool isMuxed = false;
};

int audioCandidateScore(const FormatCandidate &c, const QString &audioQuality)
{
    int score = 0;
    if (c.isHttps) {
        score += 10000;
    } else if (c.isHls) {
        score += 4000;
    }

    const int bitrate = (c.abr > 0) ? c.abr : c.tbr;
    if (c.isAudioOnly) {
        if (audioQuality == QStringLiteral("low")) {
            score += (bitrate >= 48) ? (2000 - bitrate) : bitrate;
            return score;
        }
        if (audioQuality == QStringLiteral("aac") && c.acodec.startsWith(QStringLiteral("mp4a"))) {
            score += 3000;
        } else if (audioQuality == QStringLiteral("high") && c.acodec.startsWith(QStringLiteral("opus"))) {
            score += 3000;
        }
        score += bitrate;
        return score;
    }

    // Muxed fallback when audio-only formats are ad-delayed (prefer lowest-bandwidth mp4a.40.2)
    if (c.acodec == QStringLiteral("mp4a.40.2") || c.acodec.startsWith(QStringLiteral("mp4a.40.2"))) {
        score += 2000;
    }
    if (c.height == 360) {
        score += 500;
    } else if (c.height > 0) {
        score += qMax(0, 400 - qAbs(c.height - 360));
    }
    score += qMin(bitrate, 256);
    return score;
}

const FormatCandidate *pickBestAudio(const QList<FormatCandidate> &candidates,
                                     bool wantReady,
                                     bool wantAudioOnly,
                                     const QString &audioQuality)
{
    const FormatCandidate *best = nullptr;
    int bestScore = std::numeric_limits<int>::min();
    for (const auto &c : candidates) {
        if (c.readyNow != wantReady) {
            continue;
        }
        if (wantAudioOnly && !c.isAudioOnly) {
            continue;
        }
        if (!wantAudioOnly && !c.isMuxed) {
            continue;
        }
        const int s = audioCandidateScore(c, audioQuality);
        if (s > bestScore) {
            bestScore = s;
            best = &c;
        }
    }
    return best;
}

} // namespace

bool ResolvedStream::isExpired(qint64 nowEpoch) const
{
    return (nowEpoch - resolvedAtEpoch) > kStreamTtlSeconds;
}

StreamResolver::StreamResolver(AuthManager *auth, QObject *parent)
    : QObject(parent)
    , m_auth(auth)
{
}

StreamResolver::~StreamResolver()
{
    cancelActive();
    if (m_prefetchProcess) {
        m_prefetchProcess->disconnect(this);
        m_prefetchProcess->kill();
        m_prefetchProcess->waitForFinished(500);
        m_prefetchProcess = nullptr;
    }
    m_prefetchPendingIds.clear();
    m_prefetchWaiters.clear();
}

void StreamResolver::invalidate(const QString &videoId)
{
    m_cache.remove(videoId);
    m_cacheOrder.removeAll(videoId);
}

void StreamResolver::clearCache()
{
    m_cache.clear();
    m_cacheOrder.clear();
}

void StreamResolver::insertCache(const QString &videoId, const ResolvedStream &stream)
{
    if (videoId.isEmpty() || !stream.isValid()) {
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    m_cacheOrder.removeAll(videoId);

    if (m_cache.size() >= kMaxStreamCacheEntries) {
        QStringList kept;
        kept.reserve(m_cacheOrder.size());
        for (const QString &id : std::as_const(m_cacheOrder)) {
            if (m_cache.contains(id) && m_cache.value(id).isExpired(now)) {
                m_cache.remove(id);
            } else if (m_cache.contains(id)) {
                kept.append(id);
            }
        }
        m_cacheOrder = std::move(kept);
    }

    while (m_cache.size() >= kMaxStreamCacheEntries && !m_cacheOrder.isEmpty()) {
        const QString oldest = m_cacheOrder.takeFirst();
        m_cache.remove(oldest);
    }

    m_cache.insert(videoId, stream);
    m_cacheOrder.append(videoId);
}

void StreamResolver::cancelActive()
{
    if (m_activeProcess) {
        m_activeProcess->disconnect(this);
        m_activeProcess->kill();
        m_activeProcess->deleteLater();
        m_activeProcess = nullptr;
        m_activeVideoId.clear();
    }
    m_prefetchWaiters.clear();
}

void StreamResolver::cancelPrefetch()
{
    m_prefetchPendingIds.clear();
    m_prefetchWaiters.clear();
    if (m_prefetchProcess) {
        m_prefetchProcess->disconnect(this);
        m_prefetchProcess->kill();
        m_prefetchProcess->deleteLater();
        m_prefetchProcess = nullptr;
        m_prefetchVideoId.clear();
    }
}

QStringList StreamResolver::buildYtDlpArgs(const QString &videoId, int tier) const
{
    QStringList args{
        QStringLiteral("--dump-single-json"),
        QStringLiteral("--no-playlist"),
        QStringLiteral("--no-warnings"),
        QStringLiteral("--quiet"),
        QStringLiteral("--skip-download"),
        QStringLiteral("--no-cache-dir"),
        QStringLiteral("--socket-timeout"),
        QStringLiteral("10"),
    };

    if (qEnvironmentVariableIsSet("SSL_CERT_FILE")) {
        args << QStringLiteral("--compat-options") << QStringLiteral("no-certifi");
    }

    const auto *settings = KytMusicSettings::self();
    const QString audioQuality = settings->audioQuality();

    if (tier == static_cast<int>(ResolveTier::FastDirect)) {
        args << QStringLiteral("--extractor-args")
             << QStringLiteral("youtube:player_client=ios_producer;player_skip=webpage,initial_data");
        args << QStringLiteral("-f") << formatPreferenceSpec(audioQuality, true);
    } else if (tier == static_cast<int>(ResolveTier::AuthedHybrid)) {
        args << QStringLiteral("--extractor-args")
             << QStringLiteral("youtube:player_client=web_embedded,tv_downgraded;player_skip=webpage,initial_data");
    } else {
        args << QStringLiteral("-f") << formatPreferenceSpec(audioQuality, false);
    }

    const bool allowCookies = !(m_auth && m_auth->isAnonymousMode());
    if (allowCookies && tier > static_cast<int>(ResolveTier::FastDirect)) {
        if (m_auth && !m_auth->cookieJarPath().isEmpty()) {
            args << QStringLiteral("--cookies") << m_auth->cookieJarPath();
        } else if (!settings->browserCookiesSource().isEmpty()) {
            args << QStringLiteral("--cookies-from-browser") << settings->browserCookiesSource();
        }
    }

    args << QStringLiteral("https://www.youtube.com/watch?v=%1").arg(videoId);
    return args;
}

ResolvedStream StreamResolver::parseYtDlpJson(const QByteArray &jsonBytes,
                                              const QString &videoId,
                                              qint64 nowEpoch,
                                              const QString &audioQuality)
{
    const qint64 now = (nowEpoch >= 0) ? nowEpoch : QDateTime::currentSecsSinceEpoch();

    ResolvedStream stream;
    stream.videoId = videoId;
    stream.resolvedAtEpoch = now;

    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes);
    if (!doc.isObject()) {
        return stream;
    }
    const QJsonObject obj = doc.object();
    stream.loudnessDb = obj.value(QStringLiteral("loudness")).toDouble(0.0);
    extractHeaders(obj, stream);

    const QString trackTitle = obj.value(QStringLiteral("track")).toString().trimmed();
    const QString fallbackTitle = obj.value(QStringLiteral("title")).toString().trimmed();
    QString artistName = obj.value(QStringLiteral("artist")).toString().trimmed();
    if (artistName.isEmpty()) {
        QStringList artists;
        for (const auto &v : obj.value(QStringLiteral("artists")).toArray()) {
            const QString a = v.toString().trimmed();
            if (!a.isEmpty()) {
                artists.append(a);
            }
        }
        artistName = artists.join(QStringLiteral(", "));
    }
    const QString albumName = obj.value(QStringLiteral("album")).toString().trimmed();
    QString uploaderName = obj.value(QStringLiteral("uploader")).toString().trimmed();
    if (uploaderName.isEmpty()) {
        uploaderName = obj.value(QStringLiteral("channel")).toString().trimmed();
    }
    QString releaseDate = obj.value(QStringLiteral("release_date")).toString().trimmed();
    if (releaseDate.size() == 8 && releaseDate.toInt() > 19000000) {
        releaseDate = releaseDate.left(4) + QLatin1Char('-') + releaseDate.mid(4, 2) + QLatin1Char('-') + releaseDate.right(2);
    } else if (releaseDate.isEmpty()) {
        const int yr = obj.value(QStringLiteral("release_year")).toInt();
        if (yr >= 1900) {
            releaseDate = QString::number(yr);
        }
    }
    stream.credits = InnertubeParser::parseTopicDescriptionCredits(
        obj.value(QStringLiteral("description")).toString(),
        trackTitle.isEmpty() ? fallbackTitle : trackTitle,
        artistName,
        albumName,
        uploaderName,
        releaseDate);

    const QJsonArray reqFormats = obj.value(QStringLiteral("requested_formats")).toArray();
    if (!reqFormats.isEmpty()) {
        qint64 maxAvail = extractAvailableAt(obj);
        for (const auto &val : reqFormats) {
            const QJsonObject fmt = val.toObject();
            const QString acodec = fmt.value(QStringLiteral("acodec")).toString();
            const QString vcodec = fmt.value(QStringLiteral("vcodec")).toString();
            if (!acodec.isEmpty() && acodec != QStringLiteral("none")
                && (vcodec.isEmpty() || vcodec == QStringLiteral("none") || stream.audioUrl.isEmpty())) {
                stream.audioUrl = fmt.value(QStringLiteral("url")).toString();
                stream.formatId = fmt.value(QStringLiteral("format_id")).toString();
                stream.audioCodec = acodec;
                stream.audioBitrateKbps = extractBitrateKbps(fmt);
                extractHeaders(fmt, stream);
                maxAvail = qMax(maxAvail, extractAvailableAt(fmt));
            }
        }
        stream.availableAtEpoch = maxAvail;
        return stream;
    }

    const QString directUrl = obj.value(QStringLiteral("url")).toString();
    if (!directUrl.isEmpty()) {
        stream.formatId = obj.value(QStringLiteral("format_id")).toString();
        stream.audioCodec = obj.value(QStringLiteral("acodec")).toString();
        stream.audioBitrateKbps = extractBitrateKbps(obj);
        stream.availableAtEpoch = extractAvailableAt(obj);
        stream.audioUrl = directUrl;
        return stream;
    }

    const QJsonArray formatsArr = obj.value(QStringLiteral("formats")).toArray();
    if (formatsArr.isEmpty()) {
        return stream;
    }

    QList<FormatCandidate> candidates;
    candidates.reserve(formatsArr.size());
    for (const auto &val : formatsArr) {
        const QJsonObject fmt = val.toObject();
        const QString url = fmt.value(QStringLiteral("url")).toString();
        const QString proto = fmt.value(QStringLiteral("protocol")).toString();
        if (url.isEmpty() || proto == QStringLiteral("mhtml")) {
            continue;
        }
        const QString vc = fmt.value(QStringLiteral("vcodec")).toString();
        const QString ac = fmt.value(QStringLiteral("acodec")).toString();
        const bool hasAudio = !ac.isEmpty() && ac != QStringLiteral("none");
        if (!hasAudio) {
            continue;
        }
        const bool hasVideo = !vc.isEmpty() && vc != QStringLiteral("none");

        FormatCandidate c;
        c.obj = fmt;
        c.url = url;
        c.formatId = fmt.value(QStringLiteral("format_id")).toString();
        c.protocol = proto;
        c.acodec = ac;
        c.height = fmt.value(QStringLiteral("height")).toInt();
        c.abr = qRound(fmt.value(QStringLiteral("abr")).toDouble(0.0));
        c.tbr = qRound(fmt.value(QStringLiteral("tbr")).toDouble(0.0));
        c.availableAt = extractAvailableAt(fmt);
        c.readyNow = isReadyAt(fmt, now);
        c.isHttps = (proto == QStringLiteral("https") || proto == QStringLiteral("http"));
        c.isHls = (proto == QStringLiteral("m3u8_native") || proto == QStringLiteral("m3u8"));
        c.isAudioOnly = !hasVideo;
        c.isMuxed = hasVideo;
        candidates.append(std::move(c));
    }

    const FormatCandidate *picked = pickBestAudio(candidates, true, true, audioQuality);
    if (!picked) {
        picked = pickBestAudio(candidates, true, false, audioQuality);
    }
    if (!picked) {
        picked = pickBestAudio(candidates, false, true, audioQuality);
    }
    if (!picked) {
        picked = pickBestAudio(candidates, false, false, audioQuality);
    }
    if (picked) {
        stream.audioUrl = picked->url;
        stream.formatId = picked->formatId;
        stream.audioCodec = picked->acodec;
        stream.audioBitrateKbps = (picked->abr > 0) ? picked->abr : picked->tbr;
        stream.availableAtEpoch = picked->availableAt;
        extractHeaders(picked->obj, stream);
    }
    return stream;
}

void StreamResolver::resolve(const QString &videoId, ResolveCallback cb, int startTier)
{
    if (videoId.isEmpty()) {
        cb(ResolvedStream{}, QStringLiteral("Empty videoId"));
        return;
    }

    if (startTier == 0) {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        if (m_cache.contains(videoId)) {
            const ResolvedStream cached = m_cache.value(videoId);
            if (cached.isValid() && !cached.isExpired(now)) {
                cb(cached, QString());
                return;
            }
            m_cache.remove(videoId);
            m_cacheOrder.removeAll(videoId);
        }
    }

    cancelActive();

    const int initialTier = qBound(0, startTier, kMaxTier);
    if (startTier == 0 && m_prefetchProcess && m_prefetchVideoId == videoId) {
        m_prefetchPendingIds.clear();
        m_prefetchWaiters.append(std::move(cb));
        return;
    }

    // Abort any competing background prefetch for another track so user skips resolve ASAP
    cancelPrefetch();
    resolveAttempt(videoId, initialTier, std::move(cb));
}

void StreamResolver::resolveAttempt(const QString &videoId, int tier, ResolveCallback cb)
{
    const auto *settings = KytMusicSettings::self();
    const QString exe = resolveYtDlpExecutable(settings->ytDlpPath());
    const QString audioQuality = settings->audioQuality();

    auto *proc = new QProcess(this);
    configureProcessForPlatform(proc);
    m_activeProcess = proc;
    m_activeVideoId = videoId;

    auto *timeoutTimer = new QTimer(proc);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, proc, [proc]() {
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
        }
    });
    timeoutTimer->start(kResolveTimeoutMs);

    connect(proc, &QProcess::finished, this,
            [this, proc, videoId, tier, audioQuality, cb](int exitCode, QProcess::ExitStatus exitStatus) {
                const bool isCurrent = (m_activeProcess == proc);
                if (isCurrent) {
                    m_activeProcess = nullptr;
                    m_activeVideoId.clear();
                }
                const QByteArray stdoutData = proc->readAllStandardOutput();
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();

                if (!isCurrent) {
                    return;
                }

                if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                    ResolvedStream stream = parseYtDlpJson(stdoutData, videoId, -1, audioQuality);
                    stream.resolverTier = tier;
                    if (stream.isValid()) {
                        insertCache(videoId, stream);
                        cb(stream, QString());
                        return;
                    }
                }

                if (tier < kMaxTier) {
                    resolveAttempt(videoId, tier + 1, cb);
                    return;
                }

                const QString err = (exitStatus == QProcess::NormalExit && exitCode == 0)
                                        ? QStringLiteral("yt-dlp did not return a playable audio stream URL.")
                                        : (stderrText.isEmpty() ? QStringLiteral("yt-dlp exited with code %1").arg(exitCode) : stderrText);
                cb(ResolvedStream{}, err);
            });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, cb](QProcess::ProcessError) {
        const bool isCurrent = (m_activeProcess == proc);
        if (isCurrent) {
            m_activeProcess = nullptr;
            m_activeVideoId.clear();
        }
        const QString err = proc->errorString();
        proc->deleteLater();
        if (isCurrent) {
            cb(ResolvedStream{}, QStringLiteral("Failed to launch yt-dlp: %1").arg(err));
        }
    });

    proc->start(exe, buildYtDlpArgs(videoId, tier));
}

void StreamResolver::prefetch(const QString &videoId)
{
    if (videoId.isEmpty()) {
        return;
    }
    prefetchQueue({videoId});
}

void StreamResolver::prefetchQueue(const QStringList &videoIds)
{
    m_prefetchPendingIds.clear();
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    for (const QString &videoId : videoIds) {
        if (m_prefetchPendingIds.size() >= 2) {
            break;
        }
        if (videoId.isEmpty()
            || videoId == m_activeVideoId
            || videoId == m_prefetchVideoId
            || m_prefetchPendingIds.contains(videoId)) {
            continue;
        }
        if (m_cache.contains(videoId) && !m_cache.value(videoId).isExpired(now)) {
            continue;
        }
        m_prefetchPendingIds.append(videoId);
    }

    if (!m_activeProcess && !m_prefetchProcess) {
        pumpNextPrefetch();
    }
}

void StreamResolver::pumpNextPrefetch()
{
    if (m_activeProcess || m_prefetchProcess || m_prefetchPendingIds.isEmpty()) {
        return;
    }

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QString videoId;
    while (!m_prefetchPendingIds.isEmpty()) {
        const QString candidate = m_prefetchPendingIds.takeFirst();
        if (candidate.isEmpty() || candidate == m_activeVideoId) {
            continue;
        }
        if (m_cache.contains(candidate) && !m_cache.value(candidate).isExpired(now)) {
            continue;
        }
        videoId = candidate;
        break;
    }
    if (videoId.isEmpty()) {
        return;
    }

    const int tier = static_cast<int>(ResolveTier::FastDirect);
    const auto *settings = KytMusicSettings::self();
    const QString audioQuality = settings->audioQuality();

    auto *proc = new QProcess(this);
    configureProcessForPlatform(proc);
    m_prefetchProcess = proc;
    m_prefetchVideoId = videoId;

    auto *timeoutTimer = new QTimer(proc);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, proc, [proc]() {
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
        }
    });
    timeoutTimer->start(kResolveTimeoutMs);

    connect(proc, &QProcess::finished, this,
            [this, proc, videoId, tier, audioQuality](int exitCode, QProcess::ExitStatus status) {
                const bool isCurrent = (m_prefetchProcess == proc);
                QList<ResolveCallback> waiters;
                if (isCurrent) {
                    m_prefetchProcess = nullptr;
                    m_prefetchVideoId.clear();
                    waiters.swap(m_prefetchWaiters);
                }
                const QByteArray out = proc->readAllStandardOutput();
                const QString errText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();

                if (status == QProcess::NormalExit && exitCode == 0) {
                    ResolvedStream stream = parseYtDlpJson(out, videoId, -1, audioQuality);
                    stream.resolverTier = tier;
                    if (stream.isValid()) {
                        insertCache(videoId, stream);
                        for (const auto &w : waiters) {
                            if (w) {
                                w(stream, QString());
                            }
                        }
                        if (isCurrent) {
                            pumpNextPrefetch();
                        }
                        return;
                    }
                }

                if (!waiters.isEmpty()) {
                    const ResolveCallback primary = waiters.constFirst();
                    if (tier < kMaxTier && primary) {
                        resolveAttempt(videoId, tier + 1, primary);
                        return;
                    }
                    if (primary) {
                        primary(ResolvedStream{},
                                errText.isEmpty() ? QStringLiteral("yt-dlp prefetch failed") : errText);
                    }
                }
                if (isCurrent) {
                    pumpNextPrefetch();
                }
            });

    proc->start(resolveYtDlpExecutable(settings->ytDlpPath()), buildYtDlpArgs(videoId, tier));
}

void StreamResolver::checkYtDlpVersion(VersionCallback cb)
{
    auto *proc = new QProcess(this);
    configureProcessForPlatform(proc);
    connect(proc, &QProcess::finished, this, [proc, cb = std::move(cb)](int exitCode, QProcess::ExitStatus status) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        if (status == QProcess::NormalExit && exitCode == 0 && !out.isEmpty()) {
            cb(out, QString());
        } else {
            cb(QString(), err.isEmpty() ? QStringLiteral("yt-dlp not found") : err);
        }
    });
    connect(proc, &QProcess::errorOccurred, this, [proc, cb](QProcess::ProcessError) {
        const QString err = proc->errorString();
        proc->deleteLater();
        cb(QString(), err);
    });
    proc->start(resolveYtDlpExecutable(KytMusicSettings::self()->ytDlpPath()), {QStringLiteral("--version")});
}

} // namespace KytMusic
