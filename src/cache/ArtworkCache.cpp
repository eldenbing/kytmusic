#include "ArtworkCache.h"

#include "CacheDatabase.h"
#include "kytmusic.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUrl>

#include <atomic>

namespace KytMusic {

namespace {

constexpr int kMaxDominantCacheEntries = 512;
constexpr qint64 kTouchThrottleSeconds = 60;

class ArtworkImageResponse : public QQuickImageResponse
{
public:
    ArtworkImageResponse(ArtworkCache *cache, const QString &url, const QSize &requestedSize)
        : m_requestedSize(requestedSize)
    {
        QPointer<ArtworkImageResponse> self(this);
        if (!cache || url.isEmpty()) {
            QMetaObject::invokeMethod(this, [self]() {
                if (!self) {
                    return;
                }
                self->m_error = QStringLiteral("Invalid artwork URL");
                emit self->finished();
            }, Qt::QueuedConnection);
            return;
        }

        const QString cachedPath = cache->localPathFor(url);
        QPointer<ArtworkCache> cachePtr(cache);
        if (!cachedPath.isEmpty() && QFileInfo::exists(cachedPath)) {
            startWorkerDecode(cachePtr, url, cachedPath);
            return;
        }

        QMetaObject::invokeMethod(cache, [cachePtr, self, url]() {
            if (!cachePtr || !self || self->m_cancelled.load()) {
                if (self) {
                    QMetaObject::invokeMethod(self.data(), [self]() {
                        if (!self) {
                            return;
                        }
                        self->m_error = self->m_cancelled.load()
                                          ? QString()
                                          : QStringLiteral("Artwork cache unavailable");
                        emit self->finished();
                    }, Qt::QueuedConnection);
                }
                return;
            }
            cachePtr->ensureDownloaded(url, [cachePtr, self, url](const QString &localPath) {
                if (!self) {
                    return;
                }
                if (self->m_cancelled.load()) {
                    QMetaObject::invokeMethod(self.data(), [self]() {
                        if (self) {
                            emit self->finished();
                        }
                    }, Qt::QueuedConnection);
                    return;
                }
                if (localPath.isEmpty()) {
                    QMetaObject::invokeMethod(self.data(), [self]() {
                        if (!self) {
                            return;
                        }
                        self->m_error = QStringLiteral("Failed to load artwork");
                        emit self->finished();
                    }, Qt::QueuedConnection);
                    return;
                }
                self->startWorkerDecode(cachePtr, url, localPath);
            });
        }, Qt::QueuedConnection);
    }

    void cancel() override
    {
        m_cancelled.store(true);
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return m_image.isNull() ? nullptr : QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override { return m_error; }

private:
    void startWorkerDecode(const QPointer<ArtworkCache> &cachePtr, const QString &url, const QString &filePath)
    {
        QPointer<ArtworkImageResponse> self(this);
        const QSize reqSize = m_requestedSize;
        QThreadPool::globalInstance()->start([self, cachePtr, url, filePath, reqSize]() {
            if (!self || self->m_cancelled.load()) {
                if (self) {
                    QMetaObject::invokeMethod(self.data(), [self]() {
                        if (self) {
                            emit self->finished();
                        }
                    }, Qt::QueuedConnection);
                }
                return;
            }

            QImage finalImg = ArtworkCache::decodeScaledImage(filePath, reqSize);
            QString err;
            if (finalImg.isNull()) {
                err = QStringLiteral("Failed to decode artwork");
            } else if (cachePtr) {
                QMetaObject::invokeMethod(cachePtr.data(), [cachePtr, url, filePath]() {
                    if (cachePtr) {
                        cachePtr->touchArtworkThrottled(url, filePath);
                    }
                }, Qt::QueuedConnection);
            }

            QMetaObject::invokeMethod(self.data(), [self, finalImg = std::move(finalImg), err]() mutable {
                if (!self) {
                    return;
                }
                self->m_image = std::move(finalImg);
                self->m_error = err;
                emit self->finished();
            }, Qt::QueuedConnection);
        });
    }

    QSize m_requestedSize;
    QImage m_image;
    QString m_error;
    std::atomic<bool> m_cancelled{false};
};

} // namespace

ArtworkCache::ArtworkCache(CacheDatabase *db, QObject *parent)
    : QObject(parent)
    , m_db(db)
    , m_nam(new QNetworkAccessManager(this))
{
    m_cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/artwork");
    QDir().mkpath(m_cacheDir);
}

QString ArtworkCache::pathForUrl(const QString &url) const
{
    const QByteArray hash = QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha256).toHex();
    return m_cacheDir + QLatin1Char('/') + QString::fromLatin1(hash) + QStringLiteral(".img");
}

QString ArtworkCache::localPathFor(const QString &url) const
{
    if (url.isEmpty()) {
        return QString();
    }
    return pathForUrl(url);
}

QString ArtworkCache::localFilePathIfCached(const QString &url) const
{
    if (url.isEmpty()) {
        return QString();
    }
    const QString path = pathForUrl(url);
    return QFileInfo::exists(path) ? path : QString();
}

void ArtworkCache::cacheDominantColor(const QString &url, const QColor &color)
{
    if (url.isEmpty() || !color.isValid()) {
        return;
    }
    if (m_dominantColorCache.size() >= kMaxDominantCacheEntries) {
        m_dominantColorCache.clear();
    }
    m_dominantColorCache.insert(url, color);
}

QColor ArtworkCache::dominantColorForUrl(const QString &url) const
{
    if (url.isEmpty()) {
        return QColor();
    }
    const auto it = m_dominantColorCache.constFind(url);
    if (it != m_dominantColorCache.constEnd() && it.value().isValid()) {
        return it.value();
    }
    if (!m_db) {
        return QColor();
    }
    const QString hex = m_db->artworkDominantColor(url);
    if (hex.isEmpty()) {
        return QColor();
    }
    const QColor col(hex);
    if (col.isValid()) {
        if (m_dominantColorCache.size() >= kMaxDominantCacheEntries) {
            m_dominantColorCache.clear();
        }
        m_dominantColorCache.insert(url, col);
    }
    return col;
}

qint64 ArtworkCache::totalCacheBytes() const
{
    if (m_cachedTotalBytes < 0) {
        m_cachedTotalBytes = m_db ? m_db->artworkCacheBytes() : 0;
    }
    return m_cachedTotalBytes;
}

void ArtworkCache::clearCache()
{
    QDir dir(m_cacheDir);
    const QStringList files = dir.entryList(QDir::Files);
    for (const QString &f : files) {
        dir.remove(f);
    }
    m_dominantColorCache.clear();
    m_lastTouchedEpoch.clear();
    m_cachedTotalBytes = 0;
    if (m_db) {
        m_db->clearArtworkMeta();
    }
}

QImage ArtworkCache::decodeScaledImage(const QString &filePath, const QSize &requestedSize)
{
    if (filePath.isEmpty()) {
        return QImage();
    }

    QImageReader reader(filePath);
    reader.setAutoTransform(true);

    const QSize origSize = reader.size();
    const bool hasReqWidth = requestedSize.width() > 0;
    const bool hasReqHeight = requestedSize.height() > 0;

    if (origSize.isValid() && !origSize.isEmpty() && (hasReqWidth || hasReqHeight)) {
        QSize targetSize = origSize;
        if (hasReqWidth && hasReqHeight) {
            targetSize = origSize.scaled(requestedSize, Qt::KeepAspectRatioByExpanding);
        } else if (hasReqWidth) {
            const int h = qMax(1, qRound(static_cast<double>(origSize.height()) * requestedSize.width() / origSize.width()));
            targetSize = QSize(requestedSize.width(), h);
        } else {
            const int w = qMax(1, qRound(static_cast<double>(origSize.width()) * requestedSize.height() / origSize.height()));
            targetSize = QSize(w, requestedSize.height());
        }
        // Never upscale beyond native dimensions
        if (targetSize.width() < origSize.width() && targetSize.height() < origSize.height()) {
            reader.setScaledSize(targetSize);
        }
        return reader.read();
    }

    QImage img = reader.read();
    if (img.isNull()) {
        return img;
    }
    if (hasReqWidth && hasReqHeight
        && (img.width() > requestedSize.width() || img.height() > requestedSize.height())) {
        const QSize clamped = img.size().scaled(requestedSize, Qt::KeepAspectRatioByExpanding);
        if (clamped.width() < img.width() && clamped.height() < img.height()) {
            return img.scaled(clamped, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
    } else if (hasReqWidth && img.width() > requestedSize.width()) {
        return img.scaledToWidth(requestedSize.width(), Qt::SmoothTransformation);
    } else if (hasReqHeight && img.height() > requestedSize.height()) {
        return img.scaledToHeight(requestedSize.height(), Qt::SmoothTransformation);
    }
    return img;
}

QColor ArtworkCache::extractDominantColor(const QImage &image)
{
    if (image.isNull()) {
        return QColor(QStringLiteral("#3b4252"));
    }
    const QImage small = image.convertToFormat(QImage::Format_RGB32).scaled(24, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    double rSum = 0.0;
    double gSum = 0.0;
    double bSum = 0.0;
    double weightSum = 0.0;

    for (int y = 0; y < small.height(); ++y) {
        for (int x = 0; x < small.width(); ++x) {
            const QColor c(small.pixel(x, y));
            float h = 0.0f, s = 0.0f, l = 0.0f;
            c.getHslF(&h, &s, &l);
            // Weight vibrant mid-tone pixels higher than pure black/white backgrounds
            const double weight = (l > 0.08 && l < 0.92) ? (0.3 + s * 1.7) : 0.05;
            rSum += c.redF() * weight;
            gSum += c.greenF() * weight;
            bSum += c.blueF() * weight;
            weightSum += weight;
        }
    }

    if (weightSum <= 0.0) {
        return QColor(QStringLiteral("#3b4252"));
    }
    QColor avg = QColor::fromRgbF(
        static_cast<float>(rSum / weightSum),
        static_cast<float>(gSum / weightSum),
        static_cast<float>(bSum / weightSum));
    float h = 0.0f, s = 0.0f, l = 0.0f;
    avg.getHslF(&h, &s, &l);
    l = qBound(0.18f, l, 0.42f);
    s = qBound(0.18f, s, 0.72f);
    return QColor::fromHslF(qMax(0.0f, h), s, l);
}

void ArtworkCache::touchArtworkThrottled(const QString &url, const QString &filePath)
{
    if (!m_db || url.isEmpty() || filePath.isEmpty()) {
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 last = m_lastTouchedEpoch.value(url, 0);
    if (now - last < kTouchThrottleSeconds) {
        return;
    }
    if (m_lastTouchedEpoch.size() >= 1024) {
        m_lastTouchedEpoch.clear();
    }
    m_lastTouchedEpoch.insert(url, now);
    const QColor col = dominantColorForUrl(url);
    m_db->touchArtwork(url, filePath, QFileInfo(filePath).size(), col.isValid() ? col.name() : QString());
}

void ArtworkCache::ensureDownloaded(const QString &url, DownloadCallback cb)
{
    if (url.isEmpty()) {
        if (cb) {
            cb(QString());
        }
        return;
    }

    const QString path = pathForUrl(url);
    if (QFileInfo::exists(path)) {
        touchArtworkThrottled(url, path);
        if (cb) {
            cb(path);
        }
        return;
    }

    if (m_inflightDownloads.contains(url)) {
        if (cb) {
            m_inflightDownloads[url].append(std::move(cb));
        }
        return;
    }

    m_inflightDownloads[url] = {};
    if (cb) {
        m_inflightDownloads[url].append(std::move(cb));
    }

    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KytMusic/0.1.0"));

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, path]() {
        reply->deleteLater();
        const auto callbacks = m_inflightDownloads.take(url);
        QString savedPath;
        QColor dominant;

        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray bytes = reply->readAll();
            if (!bytes.isEmpty()) {
                QSaveFile f(path);
                if (f.open(QIODevice::WriteOnly)) {
                    const qint64 written = f.write(bytes);
                    if (written == bytes.size() && f.commit()) {
                        savedPath = path;
                        if (m_cachedTotalBytes >= 0) {
                            m_cachedTotalBytes += bytes.size();
                        }
                        if (m_db) {
                            m_db->touchArtwork(url, path, bytes.size(), QString());
                            m_lastTouchedEpoch.insert(url, QDateTime::currentSecsSinceEpoch());
                            pruneIfNeeded();
                        }
                    }
                }
            }
        }

        for (const auto &callback : callbacks) {
            if (callback) {
                callback(savedPath);
            }
        }
        if (!savedPath.isEmpty()) {
            emit artworkReady(url, savedPath, dominant);
        }
    });
}

void ArtworkCache::fetchArtwork(const QString &url, FetchCallback cb)
{
    if (url.isEmpty()) {
        if (cb) {
            cb(QImage(), QString(), QColor());
        }
        return;
    }

    const QPointer<ArtworkCache> self(this);
    ensureDownloaded(url, [self, url, cb = std::move(cb)](const QString &localPath) {
        if (!self) {
            return;
        }
        if (localPath.isEmpty()) {
            if (cb) {
                cb(QImage(), QString(), QColor());
            }
            return;
        }

        const QColor cachedColor = self->dominantColorForUrl(url);
        if (cachedColor.isValid()) {
            if (cb) {
                cb(QImage(), localPath, cachedColor);
            }
            emit self->artworkReady(url, localPath, cachedColor);
            return;
        }

        QThreadPool::globalInstance()->start([self, url, localPath, cb]() {
            const QImage thumb = decodeScaledImage(localPath, QSize(64, 64));
            const QColor col = extractDominantColor(thumb);
            if (!self) {
                return;
            }
            QMetaObject::invokeMethod(self.data(), [self, url, localPath, col, cb]() {
                if (!self) {
                    return;
                }
                self->cacheDominantColor(url, col);
                if (self->m_db) {
                    self->m_db->touchArtwork(url, localPath, QFileInfo(localPath).size(), col.name());
                    self->m_lastTouchedEpoch.insert(url, QDateTime::currentSecsSinceEpoch());
                }
                if (cb) {
                    cb(QImage(), localPath, col);
                }
                emit self->artworkReady(url, localPath, col);
            }, Qt::QueuedConnection);
        });
    });
}

void ArtworkCache::pruneIfNeeded()
{
    if (!m_db) {
        return;
    }
    const qint64 maxBytes = static_cast<qint64>(KytMusicSettings::self()->artworkCacheMaxMb()) * 1024LL * 1024LL;
    const QStringList toRemove = m_db->pruneArtworkCache(maxBytes);
    for (const QString &file : toRemove) {
        const qint64 fileBytes = QFileInfo(file).size();
        if (QFile::remove(file) && m_cachedTotalBytes >= 0) {
            m_cachedTotalBytes = qMax(qint64(0), m_cachedTotalBytes - fileBytes);
        }
    }
    if (!toRemove.isEmpty()) {
        m_cachedTotalBytes = m_db->artworkCacheBytes();
    }
}

QString ArtworkCache::upgradeArtworkUrl(const QString &url, int targetSize)
{
    if (url.isEmpty() || targetSize <= 0) {
        return url;
    }
    const QUrl parsed(url);
    const QString host = parsed.host().toLower();
    const bool isGoogleCdn = (host == QStringLiteral("googleusercontent.com")
                              || host.endsWith(QStringLiteral(".googleusercontent.com"))
                              || host == QStringLiteral("ggpht.com")
                              || host.endsWith(QStringLiteral(".ggpht.com")));
    if (!isGoogleCdn) {
        return url;
    }

    static const QRegularExpression whRe(QStringLiteral("=w(\\d+)-h(\\d+)"),
                                         QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch whMatch = whRe.match(url);
    if (whMatch.hasMatch()) {
        const int w = whMatch.captured(1).toInt();
        const int h = whMatch.captured(2).toInt();
        if (qMax(w, h) >= targetSize) {
            return url;
        }
        int newW = targetSize;
        int newH = targetSize;
        if (w > 0 && h > 0 && w != h) {
            const double scale = static_cast<double>(targetSize) / qMax(w, h);
            newW = qMax(1, qRound(w * scale));
            newH = qMax(1, qRound(h * scale));
        }
        QString out = url;
        out.replace(whMatch.capturedStart(0), whMatch.capturedLength(0),
                    QStringLiteral("=w%1-h%2").arg(newW).arg(newH));
        return out;
    }

    static const QRegularExpression sRe(QStringLiteral("=s(\\d+)"),
                                        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch sMatch = sRe.match(url);
    if (sMatch.hasMatch()) {
        const int s = sMatch.captured(1).toInt();
        if (s >= targetSize) {
            return url;
        }
        QString out = url;
        out.replace(sMatch.capturedStart(0), sMatch.capturedLength(0),
                    QStringLiteral("=s%1").arg(targetSize));
        return out;
    }

    const QString path = parsed.path();
    static const QRegularExpression extRe(QStringLiteral("\\.(?:jpe?g|png|webp|gif|avif)$"),
                                          QRegularExpression::CaseInsensitiveOption);
    if (!path.contains(QLatin1Char('=')) && !extRe.match(path).hasMatch() && parsed.query().isEmpty()) {
        return url + QStringLiteral("=w%1-h%1-l90-rj").arg(targetSize);
    }

    return url;
}

ArtworkImageProvider::ArtworkImageProvider(ArtworkCache *cache)
    : m_cache(cache)
{
}

QQuickImageResponse *ArtworkImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    const QString url = QUrl::fromPercentEncoding(id.toUtf8());
    QString fetchUrl = url;
    const int desired = qMax(requestedSize.width(), requestedSize.height());
    if (desired > 0 && desired <= 128) {
        fetchUrl = ArtworkCache::upgradeArtworkUrl(url, 180);
    } else if (desired > 128 && desired <= 256) {
        fetchUrl = ArtworkCache::upgradeArtworkUrl(url, 320);
    } else if (desired > 256 && desired <= 400) {
        fetchUrl = ArtworkCache::upgradeArtworkUrl(url, 544);
    } else if (desired > 400) {
        fetchUrl = ArtworkCache::upgradeArtworkUrl(url, 800);
    }
    return new ArtworkImageResponse(m_cache, fetchUrl, requestedSize);
}

} // namespace KytMusic
