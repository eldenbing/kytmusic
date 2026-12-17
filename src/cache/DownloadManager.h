#pragma once

#include "CacheDatabase.h"
#include "ytm/YtmTypes.h"

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class QProcess;

namespace KytMusic {

class ArtworkCache;
class AuthManager;

class DownloadManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY downloadsChanged)
    Q_PROPERTY(int activeCount READ activeCount NOTIFY downloadsChanged)
    Q_PROPERTY(int downloadedCount READ downloadedCount NOTIFY downloadsChanged)
    Q_PROPERTY(QString downloadsDirectory READ downloadsDirectory NOTIFY downloadsDirectoryChanged)
    Q_PROPERTY(QString totalDownloadsSize READ totalDownloadsSize NOTIFY downloadsChanged)

public:
    DownloadManager(CacheDatabase *db,
                    AuthManager *auth,
                    ArtworkCache *artwork,
                    QObject *parent = nullptr);
    ~DownloadManager() override;

    int revision() const { return m_revision; }
    int activeCount() const;
    int downloadedCount() const;
    QString downloadsDirectory() const;
    QString totalDownloadsSize() const;

    Q_INVOKABLE QString statusFor(const QString &videoId) const;
    Q_INVOKABLE double progressFor(const QString &videoId) const;
    Q_INVOKABLE bool isDownloaded(const QString &videoId) const;
    Q_INVOKABLE QString localFilePath(const QString &videoId) const;

    Q_INVOKABLE void downloadTrack(const QVariantMap &trackMap);
    void downloadTrackItem(const TrackItem &track);
    void downloadTracks(const QList<TrackItem> &tracks);
    Q_INVOKABLE void removeDownload(const QString &videoId);
    Q_INVOKABLE void clearAllDownloads();
    Q_INVOKABLE void setDownloadsDirectory(const QString &path);
    Q_INVOKABLE void resetDownloadsDirectory();

    QList<TrackItem> completedTracks() const;

signals:
    void downloadsChanged();
    void downloadsDirectoryChanged();
    void downloadToastRequested(const QString &message);

private:
    void loadExistingDownloads();
    void pumpQueue();
    void finishActiveDownload(int exitCode, const QString &errorMsg);
    QString ensureDownloadsDirExists() const;
    QString findDownloadedFileForId(const QString &videoId) const;

    CacheDatabase *m_db = nullptr;
    AuthManager *m_auth = nullptr;
    ArtworkCache *m_artwork = nullptr;

    QHash<QString, DownloadedTrack> m_records;
    QHash<QString, double> m_progress;
    QStringList m_pendingQueue;
    QString m_activeVideoId;
    QString m_activeStdoutBuf;
    QString m_activePrintedPath;
    QProcess *m_activeProcess = nullptr;
    int m_revision = 0;
};

} // namespace KytMusic
