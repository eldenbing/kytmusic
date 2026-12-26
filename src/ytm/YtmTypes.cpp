#include "YtmTypes.h"

#include <QJsonArray>
#include <QStringList>
#include <QVariantList>

namespace KytMusic {

QJsonObject ArtistRef::toJson() const
{
    return QJsonObject{
        {QStringLiteral("name"), name},
        {QStringLiteral("browseId"), browseId},
    };
}

ArtistRef ArtistRef::fromJson(const QJsonObject &obj)
{
    return ArtistRef{
        obj.value(QStringLiteral("name")).toString(),
        obj.value(QStringLiteral("browseId")).toString(),
    };
}

QVariantMap ArtistRef::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("name"), name},
        {QStringLiteral("browseId"), browseId},
    };
}

QJsonObject AlbumRef::toJson() const
{
    return QJsonObject{
        {QStringLiteral("title"), title},
        {QStringLiteral("browseId"), browseId},
    };
}

AlbumRef AlbumRef::fromJson(const QJsonObject &obj)
{
    return AlbumRef{
        obj.value(QStringLiteral("title")).toString(),
        obj.value(QStringLiteral("browseId")).toString(),
    };
}

QVariantMap AlbumRef::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("title"), title},
        {QStringLiteral("browseId"), browseId},
    };
}

QString TrackItem::artistDisplay() const
{
    if (artists.isEmpty()) {
        return QString();
    }
    QStringList names;
    names.reserve(artists.size());
    for (const auto &artist : artists) {
        if (!artist.name.isEmpty()) {
            names.append(artist.name);
        }
    }
    return names.join(QStringLiteral(", "));
}

QJsonObject TrackItem::toJson() const
{
    QJsonArray artistArr;
    for (const auto &artist : artists) {
        artistArr.append(artist.toJson());
    }
    return QJsonObject{
        {QStringLiteral("videoId"), videoId},
        {QStringLiteral("originalVideoId"), originalVideoId},
        {QStringLiteral("title"), title},
        {QStringLiteral("artists"), artistArr},
        {QStringLiteral("album"), album.toJson()},
        {QStringLiteral("durationSeconds"), durationSeconds},
        {QStringLiteral("durationText"), durationText},
        {QStringLiteral("thumbnailUrl"), thumbnailUrl},
        {QStringLiteral("isExplicit"), isExplicit},
        {QStringLiteral("isVideo"), isVideo},
        {QStringLiteral("likeStatus"), likeStatus},
        {QStringLiteral("setVideoId"), setVideoId},
        {QStringLiteral("playlistId"), playlistId},
        {QStringLiteral("loudnessDb"), loudnessDb},
    };
}

TrackItem TrackItem::fromJson(const QJsonObject &obj)
{
    TrackItem item;
    item.videoId = obj.value(QStringLiteral("videoId")).toString();
    item.originalVideoId = obj.value(QStringLiteral("originalVideoId")).toString();
    item.title = obj.value(QStringLiteral("title")).toString();
    const QJsonArray artistArr = obj.value(QStringLiteral("artists")).toArray();
    for (const auto &val : artistArr) {
        item.artists.append(ArtistRef::fromJson(val.toObject()));
    }
    item.album = AlbumRef::fromJson(obj.value(QStringLiteral("album")).toObject());
    item.durationSeconds = obj.value(QStringLiteral("durationSeconds")).toInt();
    item.durationText = obj.value(QStringLiteral("durationText")).toString();
    item.thumbnailUrl = obj.value(QStringLiteral("thumbnailUrl")).toString();
    item.isExplicit = obj.value(QStringLiteral("isExplicit")).toBool();
    item.isVideo = obj.value(QStringLiteral("isVideo")).toBool();
    item.likeStatus = obj.value(QStringLiteral("likeStatus")).toString(QStringLiteral("INDIFFERENT"));
    item.setVideoId = obj.value(QStringLiteral("setVideoId")).toString();
    item.playlistId = obj.value(QStringLiteral("playlistId")).toString();
    item.loudnessDb = obj.value(QStringLiteral("loudnessDb")).toDouble(0.0);
    return item;
}

QVariantMap TrackItem::toVariantMap() const
{
    QVariantList artistList;
    artistList.reserve(artists.size());
    for (const auto &artist : artists) {
        artistList.append(artist.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("videoId"), videoId},
        {QStringLiteral("originalVideoId"), originalVideoId},
        {QStringLiteral("title"), title},
        {QStringLiteral("artistDisplay"), artistDisplay()},
        {QStringLiteral("artists"), artistList},
        {QStringLiteral("primaryArtistBrowseId"), artists.isEmpty() ? QString() : artists.first().browseId},
        {QStringLiteral("albumTitle"), album.title},
        {QStringLiteral("albumBrowseId"), album.browseId},
        {QStringLiteral("durationSeconds"), durationSeconds},
        {QStringLiteral("durationText"), !durationText.isEmpty() ? durationText : (durationSeconds > 0 ? formatDuration(durationSeconds) : QString())},
        {QStringLiteral("thumbnailUrl"), thumbnailUrl},
        {QStringLiteral("isExplicit"), isExplicit},
        {QStringLiteral("isVideo"), isVideo},
        {QStringLiteral("likeStatus"), likeStatus},
        {QStringLiteral("setVideoId"), setVideoId},
        {QStringLiteral("playlistId"), playlistId},
        {QStringLiteral("loudnessDb"), loudnessDb},
    };
}

TrackItem ShelfItem::toTrackItem() const
{
    TrackItem track;
    track.videoId = videoId;
    track.title = title;
    track.artists = artists;
    if (track.artists.isEmpty() && !subtitle.isEmpty()) {
        track.artists.append(ArtistRef{subtitle, QString()});
    }
    track.album = album;
    track.durationSeconds = durationSeconds;
    track.durationText = durationText;
    track.thumbnailUrl = thumbnailUrl;
    track.isExplicit = isExplicit;
    track.isVideo = isVideo;
    track.likeStatus = likeStatus;
    track.playlistId = playlistId;
    return track;
}

QString ShelfItem::kindToString(Kind kind)
{
    switch (kind) {
    case Kind::Track:
        return QStringLiteral("track");
    case Kind::Album:
        return QStringLiteral("album");
    case Kind::Playlist:
        return QStringLiteral("playlist");
    case Kind::Artist:
        return QStringLiteral("artist");
    case Kind::Mood:
        return QStringLiteral("mood");
    case Kind::Unknown:
        return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

QVariantMap ShelfItem::toVariantMap() const
{
    QVariantList artistList;
    for (const auto &artist : artists) {
        artistList.append(artist.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("kind"), kindToString(kind)},
        {QStringLiteral("title"), title},
        {QStringLiteral("subtitle"), subtitle},
        {QStringLiteral("thumbnailUrl"), thumbnailUrl},
        {QStringLiteral("videoId"), videoId},
        {QStringLiteral("browseId"), browseId},
        {QStringLiteral("playlistId"), playlistId},
        {QStringLiteral("params"), params},
        {QStringLiteral("artists"), artistList},
        {QStringLiteral("albumTitle"), album.title},
        {QStringLiteral("albumBrowseId"), album.browseId},
        {QStringLiteral("durationSeconds"), durationSeconds},
        {QStringLiteral("durationText"), durationText},
        {QStringLiteral("isExplicit"), isExplicit},
        {QStringLiteral("isVideo"), isVideo},
        {QStringLiteral("likeStatus"), likeStatus},
    };
}

QVariantMap HomeShelf::toVariantMap() const
{
    QVariantList itemsList;
    itemsList.reserve(items.size());
    for (const auto &item : items) {
        itemsList.append(item.toVariantMap());
    }
    return QVariantMap{
        {QStringLiteral("title"), title},
        {QStringLiteral("strapline"), strapline},
        {QStringLiteral("browseId"), browseId},
        {QStringLiteral("params"), params},
        {QStringLiteral("isTrackShelf"), isTrackShelf},
        {QStringLiteral("items"), itemsList},
    };
}

QVariantMap MoodChip::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("title"), title},
        {QStringLiteral("params"), params},
        {QStringLiteral("isSelected"), isSelected},
    };
}

QVariantMap SearchSuggestion::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("query"), query},
        {QStringLiteral("isHistory"), isHistory},
    };
}

QVariantMap SearchFilterChip::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("label"), label},
        {QStringLiteral("params"), params},
        {QStringLiteral("isSelected"), isSelected},
    };
}

QVariantMap LyricLine::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("timeMs"), timeMs},
        {QStringLiteral("text"), text},
    };
}

QVariantMap LyricsCandidate::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("trackName"), trackName},
        {QStringLiteral("artistName"), artistName},
        {QStringLiteral("albumName"), albumName},
        {QStringLiteral("durationSeconds"), durationSeconds},
        {QStringLiteral("durationText"), durationSeconds > 0 ? formatDuration(durationSeconds) : QString()},
        {QStringLiteral("synced"), synced},
        {QStringLiteral("source"), source},
        {QStringLiteral("score"), score},
        {QStringLiteral("lineCount"), data.lines.size()},
    };
}

QVariantMap TrackCredit::toVariantMap() const
{
    return QVariantMap{
        {QStringLiteral("role"), role},
        {QStringLiteral("value"), value},
    };
}

QVariantList CreditsData::toVariantList() const
{
    QVariantList out;
    out.reserve(entries.size());
    for (const auto &entry : entries) {
        out.append(entry.toVariantMap());
    }
    return out;
}

QString formatDuration(int seconds)
{
    if (seconds <= 0) {
        return QStringLiteral("0:00");
    }
    const int hours = seconds / 3600;
    const int minutes = (seconds % 3600) / 60;
    const int secs = seconds % 60;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes)
        .arg(secs, 2, 10, QLatin1Char('0'));
}

} // namespace KytMusic
