#include "CacheDatabase.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

namespace KytMusic {

CacheDatabase::CacheDatabase(const QString &dbPath)
    : m_dbPath(dbPath)
    , m_connectionName(QStringLiteral("kytmusic_db_%1").arg(reinterpret_cast<quintptr>(this), 0, 16))
{
}

CacheDatabase::~CacheDatabase()
{
    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen()) {
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool CacheDatabase::initialize()
{
    if (m_initialized) {
        return true;
    }

    QString path = m_dbPath;
    if (path.isEmpty()) {
        const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dataDir);
        path = dataDir + QStringLiteral("/kytmusic.db");
    } else if (path != QStringLiteral(":memory:")) {
        QDir().mkpath(QFileInfo(path).absolutePath());
    }

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(path);
    if (!db.open()) {
        return false;
    }

    QSqlQuery q(db);
    q.exec(QStringLiteral("PRAGMA journal_mode=WAL;"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS queue_items ("
        "pos INTEGER PRIMARY KEY, "
        "track_json TEXT NOT NULL)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS playback_state ("
        "id INTEGER PRIMARY KEY CHECK(id = 1), "
        "current_index INTEGER NOT NULL, "
        "position_sec REAL NOT NULL, "
        "shuffle INTEGER NOT NULL, "
        "repeat_mode INTEGER NOT NULL, "
        "playlist_id TEXT NOT NULL)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS search_history ("
        "query TEXT PRIMARY KEY, "
        "last_used INTEGER NOT NULL)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS local_history ("
        "video_id TEXT PRIMARY KEY, "
        "track_json TEXT NOT NULL, "
        "played_at INTEGER NOT NULL)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS artwork_meta ("
        "url TEXT PRIMARY KEY, "
        "file_path TEXT NOT NULL, "
        "size_bytes INTEGER NOT NULL, "
        "dominant_color TEXT NOT NULL, "
        "last_access INTEGER NOT NULL)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS track_version_overrides ("
        "source_video_id TEXT PRIMARY KEY, "
        "target_json TEXT NOT NULL, "
        "is_manual INTEGER NOT NULL DEFAULT 0, "
        "updated_at INTEGER NOT NULL)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS pinned_playlists ("
        "browse_id TEXT PRIMARY KEY, "
        "playlist_id TEXT NOT NULL, "
        "title TEXT NOT NULL, "
        "subtitle TEXT NOT NULL, "
        "thumbnail_url TEXT NOT NULL, "
        "pinned_at INTEGER NOT NULL)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS saved_albums ("
        "browse_id TEXT PRIMARY KEY, "
        "playlist_id TEXT NOT NULL, "
        "title TEXT NOT NULL, "
        "artist TEXT NOT NULL, "
        "artist_browse_id TEXT NOT NULL, "
        "subtitle TEXT NOT NULL, "
        "year TEXT NOT NULL, "
        "thumbnail_url TEXT NOT NULL, "
        "is_explicit INTEGER NOT NULL DEFAULT 0, "
        "saved_at INTEGER NOT NULL)"));
    q.exec(QStringLiteral(
        "CREATE TABLE IF NOT EXISTS downloaded_tracks ("
        "video_id TEXT PRIMARY KEY, "
        "track_json TEXT NOT NULL, "
        "file_path TEXT NOT NULL, "
        "artwork_path TEXT NOT NULL, "
        "file_size_bytes INTEGER NOT NULL DEFAULT 0, "
        "status TEXT NOT NULL, "
        "error_message TEXT NOT NULL, "
        "downloaded_at INTEGER NOT NULL)"));

    m_initialized = true;
    return true;
}

bool CacheDatabase::isOpen() const
{
    return m_initialized && QSqlDatabase::database(m_connectionName, false).isOpen();
}

bool CacheDatabase::saveQueue(const SavedQueueState &state)
{
    if (!isOpen()) {
        return false;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.transaction()) {
        return false;
    }

    QSqlQuery clearQ(db);
    if (!clearQ.exec(QStringLiteral("DELETE FROM queue_items"))) {
        db.rollback();
        return false;
    }

    QSqlQuery insQ(db);
    insQ.prepare(QStringLiteral("INSERT INTO queue_items(pos, track_json) VALUES (?, ?)"));
    for (int i = 0; i < state.tracks.size(); ++i) {
        insQ.addBindValue(i);
        insQ.addBindValue(QString::fromUtf8(QJsonDocument(state.tracks.at(i).toJson()).toJson(QJsonDocument::Compact)));
        if (!insQ.exec()) {
            db.rollback();
            return false;
        }
    }

    QSqlQuery stateQ(db);
    stateQ.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO playback_state(id, current_index, position_sec, shuffle, repeat_mode, playlist_id) "
        "VALUES (1, ?, ?, ?, ?, ?)"));
    stateQ.addBindValue(state.currentIndex);
    stateQ.addBindValue(state.positionSeconds);
    stateQ.addBindValue(state.shuffle ? 1 : 0);
    stateQ.addBindValue(state.repeatMode);
    stateQ.addBindValue(state.playlistId);
    if (!stateQ.exec()) {
        db.rollback();
        return false;
    }

    return db.commit();
}

SavedQueueState CacheDatabase::loadQueue() const
{
    SavedQueueState state;
    if (!isOpen()) {
        return state;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);

    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT track_json FROM queue_items ORDER BY pos ASC"))) {
        while (q.next()) {
            const QJsonObject obj = QJsonDocument::fromJson(q.value(0).toString().toUtf8()).object();
            TrackItem t = TrackItem::fromJson(obj);
            if (t.isValid()) {
                state.tracks.append(std::move(t));
            }
        }
    }

    QSqlQuery sq(db);
    if (sq.exec(QStringLiteral("SELECT current_index, position_sec, shuffle, repeat_mode, playlist_id FROM playback_state WHERE id = 1"))
        && sq.next()) {
        state.currentIndex = sq.value(0).toInt();
        state.positionSeconds = sq.value(1).toDouble();
        state.shuffle = sq.value(2).toInt() != 0;
        state.repeatMode = sq.value(3).toInt();
        state.playlistId = sq.value(4).toString();
    }

    return state;
}

void CacheDatabase::addSearchQuery(const QString &query)
{
    if (!isOpen() || query.trimmed().isEmpty()) {
        return;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO search_history(query, last_used) VALUES (?, ?)"));
    q.addBindValue(query.trimmed());
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
}

void CacheDatabase::removeSearchQuery(const QString &query)
{
    if (!isOpen() || query.trimmed().isEmpty()) {
        return;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("DELETE FROM search_history WHERE query = ?"));
    q.addBindValue(query.trimmed());
    q.exec();
}

QStringList CacheDatabase::recentSearchQueries(int limit) const
{
    QStringList out;
    if (!isOpen()) {
        return out;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT query FROM search_history ORDER BY last_used DESC LIMIT ?"));
    q.addBindValue(limit);
    if (q.exec()) {
        while (q.next()) {
            out.append(q.value(0).toString());
        }
    }
    return out;
}

void CacheDatabase::clearSearchHistory()
{
    if (!isOpen()) {
        return;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.exec(QStringLiteral("DELETE FROM search_history"));
}

void CacheDatabase::recordPlayHistory(const TrackItem &track)
{
    if (!isOpen() || !track.isValid()) {
        return;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO local_history(video_id, track_json, played_at) VALUES (?, ?, ?)"));
    q.addBindValue(track.videoId);
    q.addBindValue(QString::fromUtf8(QJsonDocument(track.toJson()).toJson(QJsonDocument::Compact)));
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
}

QList<TrackItem> CacheDatabase::localHistory(int limit) const
{
    QList<TrackItem> out;
    if (!isOpen()) {
        return out;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT track_json FROM local_history ORDER BY played_at DESC LIMIT ?"));
    q.addBindValue(limit);
    if (q.exec()) {
        while (q.next()) {
            TrackItem t = TrackItem::fromJson(QJsonDocument::fromJson(q.value(0).toString().toUtf8()).object());
            if (t.isValid()) {
                out.append(std::move(t));
            }
        }
    }
    return out;
}

void CacheDatabase::clearLocalHistory()
{
    if (!isOpen()) {
        return;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.exec(QStringLiteral("DELETE FROM local_history"));
}

void CacheDatabase::touchArtwork(const QString &url, const QString &filePath, qint64 bytes, const QString &dominantColor)
{
    if (!isOpen() || url.isEmpty()) {
        return;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO artwork_meta(url, file_path, size_bytes, dominant_color, last_access) "
        "VALUES (?, ?, ?, ?, ?)"));
    q.addBindValue(url);
    q.addBindValue(filePath);
    q.addBindValue(bytes);
    q.addBindValue(dominantColor);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
}

QString CacheDatabase::artworkDominantColor(const QString &url) const
{
    if (!isOpen() || url.isEmpty()) {
        return QString();
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("SELECT dominant_color FROM artwork_meta WHERE url = ?"));
    q.addBindValue(url);
    if (q.exec() && q.next()) {
        return q.value(0).toString();
    }
    return QString();
}

qint64 CacheDatabase::artworkCacheBytes() const
{
    if (!isOpen()) {
        return 0;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral("SELECT COALESCE(SUM(size_bytes), 0) FROM artwork_meta")) && q.next()) {
        return q.value(0).toLongLong();
    }
    return 0;
}

QStringList CacheDatabase::pruneArtworkCache(qint64 maxBytes)
{
    QStringList removedFiles;
    if (!isOpen()) {
        return removedFiles;
    }
    qint64 total = artworkCacheBytes();
    if (total <= maxBytes) {
        return removedFiles;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT url, file_path, size_bytes FROM artwork_meta ORDER BY last_access ASC"))) {
        QStringList urlsToDelete;
        while (q.next() && total > maxBytes) {
            urlsToDelete.append(q.value(0).toString());
            removedFiles.append(q.value(1).toString());
            total -= q.value(2).toLongLong();
        }
        QSqlQuery del(db);
        del.prepare(QStringLiteral("DELETE FROM artwork_meta WHERE url = ?"));
        for (const QString &u : urlsToDelete) {
            del.addBindValue(u);
            del.exec();
        }
    }
    return removedFiles;
}

void CacheDatabase::clearArtworkMeta()
{
    if (!isOpen()) {
        return;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.exec(QStringLiteral("DELETE FROM artwork_meta"));
}

void CacheDatabase::saveTrackVersionOverride(const QString &sourceVideoId,
                                             const TrackItem &targetTrack,
                                             bool isManual)
{
    if (!isOpen() || sourceVideoId.isEmpty() || !targetTrack.isValid()) {
        return;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO track_version_overrides(source_video_id, target_json, is_manual, updated_at) "
        "VALUES (?, ?, ?, ?)"));
    q.addBindValue(sourceVideoId);
    q.addBindValue(QString::fromUtf8(QJsonDocument(targetTrack.toJson()).toJson(QJsonDocument::Compact)));
    q.addBindValue(isManual ? 1 : 0);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
}

std::optional<TrackItem> CacheDatabase::trackVersionOverride(const QString &sourceVideoId, bool *isManualOut) const
{
    if (!isOpen() || sourceVideoId.isEmpty()) {
        return std::nullopt;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT target_json, is_manual FROM track_version_overrides WHERE source_video_id = ?"));
    q.addBindValue(sourceVideoId);
    if (q.exec() && q.next()) {
        const QJsonObject obj = QJsonDocument::fromJson(q.value(0).toString().toUtf8()).object();
        TrackItem t = TrackItem::fromJson(obj);
        if (t.isValid()) {
            if (isManualOut) {
                *isManualOut = q.value(1).toInt() != 0;
            }
            return t;
        }
    }
    return std::nullopt;
}

void CacheDatabase::clearTrackVersionOverrides(bool autoOnly)
{
    if (!isOpen()) {
        return;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (autoOnly) {
        q.exec(QStringLiteral("DELETE FROM track_version_overrides WHERE is_manual = 0"));
    } else {
        q.exec(QStringLiteral("DELETE FROM track_version_overrides"));
    }
}

bool CacheDatabase::pinPlaylist(const PinnedPlaylist &playlist)
{
    if (!isOpen() || playlist.browseId.trimmed().isEmpty()) {
        return false;
    }
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QSqlQuery q(db);
    q.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO pinned_playlists(browse_id, playlist_id, title, subtitle, thumbnail_url, pinned_at) "
        "VALUES (?, ?, ?, ?, ?, ?)"));
    q.addBindValue(playlist.browseId.trimmed());
    q.addBindValue(playlist.playlistId.trimmed());
    q.addBindValue(playlist.title.trimmed());
    q.addBindValue(playlist.subtitle.trimmed());
    q.addBindValue(playlist.thumbnailUrl.trimmed());
    q.addBindValue(playlist.pinnedAt > 0 ? playlist.pinnedAt : QDateTime::currentSecsSinceEpoch());
    return q.exec();
}

bool CacheDatabase::unpinPlaylist(const QString &browseId)
{
    if (!isOpen() || browseId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("DELETE FROM pinned_playlists WHERE browse_id = ?"));
    q.addBindValue(browseId.trimmed());
    return q.exec();
}

QList<PinnedPlaylist> CacheDatabase::pinnedPlaylists() const
{
    QList<PinnedPlaylist> out;
    if (!isOpen()) {
        return out;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral(
            "SELECT browse_id, playlist_id, title, subtitle, thumbnail_url, pinned_at "
            "FROM pinned_playlists ORDER BY pinned_at DESC"))) {
        while (q.next()) {
            PinnedPlaylist p;
            p.browseId = q.value(0).toString();
            p.playlistId = q.value(1).toString();
            p.title = q.value(2).toString();
            p.subtitle = q.value(3).toString();
            p.thumbnailUrl = q.value(4).toString();
            p.pinnedAt = q.value(5).toLongLong();
            if (!p.browseId.isEmpty()) {
                out.append(std::move(p));
            }
        }
    }
    return out;
}

bool CacheDatabase::isPlaylistPinned(const QString &browseId) const
{
    if (!isOpen() || browseId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("SELECT 1 FROM pinned_playlists WHERE browse_id = ? LIMIT 1"));
    q.addBindValue(browseId.trimmed());
    return q.exec() && q.next();
}

bool CacheDatabase::saveAlbum(const SavedAlbum &album)
{
    if (!isOpen() || album.browseId.trimmed().isEmpty()) {
        return false;
    }
    auto nn = [](const QString &s) { return s.isNull() ? QStringLiteral("") : s; };
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO saved_albums"
        "(browse_id, playlist_id, title, artist, artist_browse_id, subtitle, year, thumbnail_url, is_explicit, saved_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(nn(album.browseId.trimmed()));
    q.addBindValue(nn(album.playlistId.trimmed()));
    q.addBindValue(nn(album.title.trimmed()));
    q.addBindValue(nn(album.artist.trimmed()));
    q.addBindValue(nn(album.artistBrowseId.trimmed()));
    q.addBindValue(nn(album.subtitle.trimmed()));
    q.addBindValue(nn(album.year.trimmed()));
    q.addBindValue(nn(album.thumbnailUrl.trimmed()));
    q.addBindValue(album.isExplicit ? 1 : 0);
    q.addBindValue(album.savedAt > 0 ? album.savedAt : QDateTime::currentSecsSinceEpoch());
    return q.exec();
}

bool CacheDatabase::removeSavedAlbum(const QString &browseId)
{
    if (!isOpen() || browseId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("DELETE FROM saved_albums WHERE browse_id = ?"));
    q.addBindValue(browseId.trimmed());
    return q.exec();
}

QList<SavedAlbum> CacheDatabase::savedAlbums() const
{
    QList<SavedAlbum> out;
    if (!isOpen()) {
        return out;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral(
            "SELECT browse_id, playlist_id, title, artist, artist_browse_id, subtitle, year, thumbnail_url, is_explicit, saved_at "
            "FROM saved_albums ORDER BY saved_at DESC"))) {
        while (q.next()) {
            SavedAlbum a;
            a.browseId = q.value(0).toString();
            a.playlistId = q.value(1).toString();
            a.title = q.value(2).toString();
            a.artist = q.value(3).toString();
            a.artistBrowseId = q.value(4).toString();
            a.subtitle = q.value(5).toString();
            a.year = q.value(6).toString();
            a.thumbnailUrl = q.value(7).toString();
            a.isExplicit = q.value(8).toInt() != 0;
            a.savedAt = q.value(9).toLongLong();
            if (!a.browseId.isEmpty()) {
                out.append(std::move(a));
            }
        }
    }
    return out;
}

bool CacheDatabase::isAlbumSaved(const QString &browseId) const
{
    if (!isOpen() || browseId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("SELECT 1 FROM saved_albums WHERE browse_id = ? LIMIT 1"));
    q.addBindValue(browseId.trimmed());
    return q.exec() && q.next();
}

bool CacheDatabase::upsertDownload(const DownloadedTrack &download)
{
    if (!isOpen() || download.videoId.trimmed().isEmpty()) {
        return false;
    }
    auto nn = [](const QString &s) { return s.isNull() ? QStringLiteral("") : s; };
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO downloaded_tracks"
        "(video_id, track_json, file_path, artwork_path, file_size_bytes, status, error_message, downloaded_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(nn(download.videoId.trimmed()));
    q.addBindValue(QString::fromUtf8(QJsonDocument(download.track.toJson()).toJson(QJsonDocument::Compact)));
    q.addBindValue(nn(download.filePath));
    q.addBindValue(nn(download.artworkPath));
    q.addBindValue(download.fileSizeBytes);
    q.addBindValue(nn(download.status.trimmed()));
    q.addBindValue(nn(download.errorMessage));
    q.addBindValue(download.downloadedAt > 0 ? download.downloadedAt : QDateTime::currentSecsSinceEpoch());
    return q.exec();
}

bool CacheDatabase::removeDownload(const QString &videoId)
{
    if (!isOpen() || videoId.trimmed().isEmpty()) {
        return false;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral("DELETE FROM downloaded_tracks WHERE video_id = ?"));
    q.addBindValue(videoId.trimmed());
    return q.exec();
}

std::optional<DownloadedTrack> CacheDatabase::downloadedTrack(const QString &videoId) const
{
    if (!isOpen() || videoId.trimmed().isEmpty()) {
        return std::nullopt;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare(QStringLiteral(
        "SELECT video_id, track_json, file_path, artwork_path, file_size_bytes, status, error_message, downloaded_at "
        "FROM downloaded_tracks WHERE video_id = ?"));
    q.addBindValue(videoId.trimmed());
    if (q.exec() && q.next()) {
        DownloadedTrack d;
        d.videoId = q.value(0).toString();
        d.track = TrackItem::fromJson(QJsonDocument::fromJson(q.value(1).toString().toUtf8()).object());
        d.filePath = q.value(2).toString();
        d.artworkPath = q.value(3).toString();
        d.fileSizeBytes = q.value(4).toLongLong();
        d.status = q.value(5).toString();
        d.errorMessage = q.value(6).toString();
        d.downloadedAt = q.value(7).toLongLong();
        return d;
    }
    return std::nullopt;
}

QList<DownloadedTrack> CacheDatabase::allDownloads() const
{
    QList<DownloadedTrack> out;
    if (!isOpen()) {
        return out;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    if (q.exec(QStringLiteral(
            "SELECT video_id, track_json, file_path, artwork_path, file_size_bytes, status, error_message, downloaded_at "
            "FROM downloaded_tracks ORDER BY downloaded_at DESC"))) {
        while (q.next()) {
            DownloadedTrack d;
            d.videoId = q.value(0).toString();
            d.track = TrackItem::fromJson(QJsonDocument::fromJson(q.value(1).toString().toUtf8()).object());
            d.filePath = q.value(2).toString();
            d.artworkPath = q.value(3).toString();
            d.fileSizeBytes = q.value(4).toLongLong();
            d.status = q.value(5).toString();
            d.errorMessage = q.value(6).toString();
            d.downloadedAt = q.value(7).toLongLong();
            if (!d.videoId.isEmpty()) {
                out.append(std::move(d));
            }
        }
    }
    return out;
}

void CacheDatabase::clearDownloads()
{
    if (!isOpen()) {
        return;
    }
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.exec(QStringLiteral("DELETE FROM downloaded_tracks"));
}

} // namespace KytMusic
