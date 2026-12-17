#pragma once

#include "ytm/YtmTypes.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>

#include <optional>

namespace KytMusic {

struct SavedQueueState {
    QList<TrackItem> tracks;
    int currentIndex = -1;
    double positionSeconds = 0.0;
    bool shuffle = false;
    int repeatMode = 0;
    QString playlistId;
};

struct PinnedPlaylist {
    QString browseId;
    QString playlistId;
    QString title;
    QString subtitle;
    QString thumbnailUrl;
    qint64 pinnedAt = 0;
};

struct SavedAlbum {
    QString browseId;
    QString playlistId;
    QString title;
    QString artist;
    QString artistBrowseId;
    QString subtitle;
    QString year;
    QString thumbnailUrl;
    bool isExplicit = false;
    qint64 savedAt = 0;
};

struct DownloadedTrack {
    QString videoId;
    TrackItem track;
    QString filePath;
    QString artworkPath;
    qint64 fileSizeBytes = 0;
    QString status; // queued, downloading, completed, failed
    QString errorMessage;
    qint64 downloadedAt = 0;
};

class CacheDatabase
{
public:
    explicit CacheDatabase(const QString &dbPath = QString());
    ~CacheDatabase();

    bool initialize();
    bool isOpen() const;

    bool saveQueue(const SavedQueueState &state);
    SavedQueueState loadQueue() const;

    void addSearchQuery(const QString &query);
    void removeSearchQuery(const QString &query);
    QStringList recentSearchQueries(int limit = 15) const;
    void clearSearchHistory();

    void recordPlayHistory(const TrackItem &track);
    QList<TrackItem> localHistory(int limit = 100) const;
    void clearLocalHistory();

    void touchArtwork(const QString &url, const QString &filePath, qint64 bytes, const QString &dominantColor);
    QString artworkDominantColor(const QString &url) const;
    qint64 artworkCacheBytes() const;
    QStringList pruneArtworkCache(qint64 maxBytes);
    void clearArtworkMeta();

    void saveTrackVersionOverride(const QString &sourceVideoId, const TrackItem &targetTrack, bool isManual);
    std::optional<TrackItem> trackVersionOverride(const QString &sourceVideoId, bool *isManualOut = nullptr) const;
    void clearTrackVersionOverrides(bool autoOnly = false);

    bool pinPlaylist(const PinnedPlaylist &playlist);
    bool unpinPlaylist(const QString &browseId);
    QList<PinnedPlaylist> pinnedPlaylists() const;
    bool isPlaylistPinned(const QString &browseId) const;

    bool saveAlbum(const SavedAlbum &album);
    bool removeSavedAlbum(const QString &browseId);
    QList<SavedAlbum> savedAlbums() const;
    bool isAlbumSaved(const QString &browseId) const;

    bool upsertDownload(const DownloadedTrack &download);
    bool removeDownload(const QString &videoId);
    std::optional<DownloadedTrack> downloadedTrack(const QString &videoId) const;
    QList<DownloadedTrack> allDownloads() const;
    void clearDownloads();

private:
    QString m_dbPath;
    QString m_connectionName;
    bool m_initialized = false;
};

} // namespace KytMusic
