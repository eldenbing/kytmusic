#include "ArtworkCache.h"

#include "CacheDatabase.h"
#include "kytmusic.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace KytMusic {

namespace {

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

        QPointer<ArtworkCache> cachePtr(cache);
        QMetaObject::invokeMethod(cache, [cachePtr, self, url, requestedSize]() {
            if (!cachePtr || !self) {
                if (self) {
                    QMetaObject::invokeMethod(self.data(), [self]() {
                        if (!self) {
                            return;
                        }
                        self->m_error = QStringLiteral("Artwork cache unavailable");
                        emit self->finished();
                    }, Qt::QueuedConnection);
                }
                return;
            }
            cachePtr->fetchArtwork(url, [self, requestedSize](const QImage &img, const QString &, const QColor &) {
                if (!self) {
                    return;
                }
                QImage finalImg;
                QString err;
                if (img.isNull()) {
                    err = QStringLiteral("Failed to load artwork");
                } else if (requestedSize.width() > 0 && requestedSize.height() > 0) {
                    finalImg = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                } else if (requestedSize.width() > 0 && img.width() > requestedSize.width()) {
                    finalImg = img.scaledToWidth(requestedSize.width(), Qt::SmoothTransformation);
                } else if (requestedSize.height() > 0 && img.height() > requestedSize.height()) {
                    finalImg = img.scaledToHeight(requestedSize.height(), Qt::SmoothTransformation);
                } else {
                    finalImg = img;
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
        }, Qt::QueuedConnection);
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return m_image.isNull() ? nullptr : QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override { return m_error; }

private:
    QSize m_requestedSize;
    QImage m_image;
    QString m_error;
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

QString ArtworkCache::localFilePathIfCached(const QString &url) const
{
    if (url.isEmpty()) {
        return QString();
    }
    const QString path = pathForUrl(url);
    return QFileInfo::exists(path) ? path : QString();
}

QColor ArtworkCache::dominantColorForUrl(const QString &url) const
{
    if (!m_db || url.isEmpty()) {
        return QColor();
    }
    const QString hex = m_db->artworkDominantColor(url);
    return hex.isEmpty() ? QColor() : QColor(hex);
}

qint64 ArtworkCache::totalCacheBytes() const
{
    return m_db ? m_db->artworkCacheBytes() : 0;
}

void ArtworkCache::clearCache()
{
    QDir dir(m_cacheDir);
    const QStringList files = dir.entryList(QDir::Files);
    for (const QString &f : files) {
        dir.remove(f);
    }
    if (m_db) {
        m_db->clearArtworkMeta();
    }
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

void ArtworkCache::fetchArtwork(const QString &url, FetchCallback cb)
{
    if (url.isEmpty()) {
        if (cb) {
            cb(QImage(), QString(), QColor());
        }
        return;
    }

    const QString path = pathForUrl(url);
    if (QFileInfo::exists(path)) {
        QImage img(path);
        if (!img.isNull()) {
            QColor col = dominantColorForUrl(url);
            if (!col.isValid()) {
                col = extractDominantColor(img);
            }
            if (m_db) {
                m_db->touchArtwork(url, path, QFileInfo(path).size(), col.name());
            }
            if (cb) {
                cb(img, path, col);
            }
            emit artworkReady(url, path, col);
            return;
        }
    }

    if (m_inflight.contains(url)) {
        if (cb) {
            m_inflight[url].append(std::move(cb));
        }
        return;
    }

    m_inflight[url] = {};
    if (cb) {
        m_inflight[url].append(std::move(cb));
    }

    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KytMusic/0.1.0"));

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, path]() {
        reply->deleteLater();
        const auto callbacks = m_inflight.take(url);
        QImage img;
        QColor col;
        QString savedPath;

        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray bytes = reply->readAll();
            if (img.loadFromData(bytes)) {
                QFile f(path);
                if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    f.write(bytes);
                    f.close();
                    savedPath = path;
                    col = extractDominantColor(img);
                    if (m_db) {
                        m_db->touchArtwork(url, path, bytes.size(), col.name());
                        pruneIfNeeded();
                    }
                }
            }
        }

        for (const auto &callback : callbacks) {
            if (callback) {
                callback(img, savedPath, col);
            }
        }
        if (!savedPath.isEmpty()) {
            emit artworkReady(url, savedPath, col);
        }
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
        QFile::remove(file);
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
    if (desired >= 500) {
        fetchUrl = ArtworkCache::upgradeArtworkUrl(url, 1200);
    } else if (desired > 200) {
        fetchUrl = ArtworkCache::upgradeArtworkUrl(url, qMax(desired, 544));
    }
    return new ArtworkImageResponse(m_cache, fetchUrl, requestedSize);
}

} // namespace KytMusic
