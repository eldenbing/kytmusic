#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QQuickAsyncImageProvider>
#include <QString>
#include <functional>

class QNetworkAccessManager;

namespace KytMusic {

class CacheDatabase;

class ArtworkCache : public QObject
{
    Q_OBJECT

public:
    explicit ArtworkCache(CacheDatabase *db, QObject *parent = nullptr);

    using FetchCallback = std::function<void(const QImage &image, const QString &localPath, const QColor &dominant)>;

    void fetchArtwork(const QString &url, FetchCallback cb);
    QString localFilePathIfCached(const QString &url) const;
    QColor dominantColorForUrl(const QString &url) const;
    qint64 totalCacheBytes() const;
    void clearCache();

    static QColor extractDominantColor(const QImage &image);
    static QString upgradeArtworkUrl(const QString &url, int targetSize = 1200);

signals:
    void artworkReady(const QString &url, const QString &localPath, const QColor &dominantColor);

private:
    QString pathForUrl(const QString &url) const;
    void pruneIfNeeded();

    CacheDatabase *m_db = nullptr;
    QNetworkAccessManager *m_nam = nullptr;
    QString m_cacheDir;
    QHash<QString, QList<FetchCallback>> m_inflight;
};

class ArtworkImageProvider : public QQuickAsyncImageProvider
{
public:
    explicit ArtworkImageProvider(ArtworkCache *cache);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    ArtworkCache *m_cache = nullptr;
};

} // namespace KytMusic
