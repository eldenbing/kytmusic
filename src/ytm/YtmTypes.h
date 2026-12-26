#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVariantMap>

namespace KytMusic {

struct ArtistRef {
    QString name;
    QString browseId;

    bool operator==(const ArtistRef &other) const = default;
    QJsonObject toJson() const;
    static ArtistRef fromJson(const QJsonObject &obj);
    QVariantMap toVariantMap() const;
};

struct AlbumRef {
    QString title;
    QString browseId;

    bool operator==(const AlbumRef &other) const = default;
    QJsonObject toJson() const;
    static AlbumRef fromJson(const QJsonObject &obj);
    QVariantMap toVariantMap() const;
};

struct TrackItem {
    QString videoId;
    QString originalVideoId;
    QString title;
    QList<ArtistRef> artists;
    AlbumRef album;
    int durationSeconds = 0;
    QString durationText;
    QString thumbnailUrl;
    bool isExplicit = false;
    bool isVideo = false;
    QString likeStatus = QStringLiteral("INDIFFERENT");
    QString setVideoId;
    QString playlistId;
    double loudnessDb = 0.0;

    bool isValid() const { return !videoId.isEmpty(); }
    QString artistDisplay() const;
    QJsonObject toJson() const;
    static TrackItem fromJson(const QJsonObject &obj);
    QVariantMap toVariantMap() const;
};

struct ShelfItem {
    enum class Kind {
        Track,
        Album,
        Playlist,
        Artist,
        Mood,
        Unknown
    };

    Kind kind = Kind::Unknown;
    QString title;
    QString subtitle;
    QString thumbnailUrl;
    QString videoId;
    QString browseId;
    QString playlistId;
    QString params;
    QList<ArtistRef> artists;
    AlbumRef album;
    int durationSeconds = 0;
    QString durationText;
    bool isExplicit = false;
    bool isVideo = false;
    QString likeStatus = QStringLiteral("INDIFFERENT");

    TrackItem toTrackItem() const;
    QVariantMap toVariantMap() const;
    static QString kindToString(Kind kind);
};

struct HomeShelf {
    QString title;
    QString strapline;
    QString browseId;
    QString params;
    QList<ShelfItem> items;
    bool isTrackShelf = false;

    QVariantMap toVariantMap() const;
};

struct MoodChip {
    QString title;
    QString params;
    bool isSelected = false;

    QVariantMap toVariantMap() const;
};

struct HomePageData {
    QList<MoodChip> chips;
    QList<HomeShelf> shelves;
    QString continuation;
};

struct BrowseDetailData {
    QString browseId;
    QString title;
    QString subtitle;
    QString secondSubtitle;
    QString description;
    QString thumbnailUrl;
    QString playlistId;
    QString radioPlaylistId;
    bool isArtist = false;
    bool isAlbum = false;
    bool isPlaylist = false;
    bool isExplicit = false;
    bool isEditable = false;
    bool isSubscribed = false;
    QString subscribeChannelId;
    QList<TrackItem> tracks;
    QList<HomeShelf> shelves;
    QString continuation;
};

struct SearchSuggestion {
    QString query;
    bool isHistory = false;

    QVariantMap toVariantMap() const;
};

struct SearchFilterChip {
    QString label;
    QString params;
    bool isSelected = false;

    QVariantMap toVariantMap() const;
};

struct SearchResultsData {
    QList<SearchFilterChip> filters;
    ShelfItem topResult;
    bool hasTopResult = false;
    QList<TrackItem> tracks;
    QList<TrackItem> videoTracks;
    QList<HomeShelf> shelves;
    QString continuation;
};

struct NextQueueData {
    QList<TrackItem> tracks;
    QString playlistId;
    QString lyricsBrowseId;
    QString creditsBrowseId;
    QString relatedBrowseId;
    QString continuation;
};

struct TrackCredit {
    QString role;
    QString value;

    bool operator==(const TrackCredit &other) const = default;
    QVariantMap toVariantMap() const;
};

struct CreditsData {
    QString title;
    QString source;
    QList<TrackCredit> entries;

    bool isEmpty() const { return entries.isEmpty(); }
    QVariantList toVariantList() const;
};

struct LyricLine {
    int timeMs = -1;
    QString text;

    bool operator==(const LyricLine &other) const = default;
    QVariantMap toVariantMap() const;
};

struct LyricsData {
    bool synced = false;
    QString source;
    QList<LyricLine> lines;
};

struct LyricsCandidate {
    qint64 id = 0;
    QString trackName;
    QString artistName;
    QString albumName;
    int durationSeconds = 0;
    bool synced = false;
    bool artistMatched = true;
    QString source;
    int score = 0;
    LyricsData data;

    QVariantMap toVariantMap() const;
};

struct LyricsLookupResult {
    LyricsData selected;
    QList<LyricsCandidate> candidates;
};

QString formatDuration(int seconds);

} // namespace KytMusic
