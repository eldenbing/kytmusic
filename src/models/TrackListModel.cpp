#include "TrackListModel.h"

#include "ytm/InnertubeParser.h"

#include <QUrl>

namespace KytMusic {

namespace {

QString artworkSourceFor(const QString &thumbnailUrl)
{
    return thumbnailUrl.isEmpty()
               ? QString()
               : QStringLiteral("image://artwork/%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(thumbnailUrl)));
}

} // namespace

TrackListModel::TrackListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int TrackListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_tracks.size();
}

QVariant TrackListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_tracks.size()) {
        return {};
    }
    const TrackItem &t = m_tracks.at(index.row());
    switch (role) {
    case VideoIdRole:
        return t.videoId;
    case TitleRole:
        return t.title;
    case ArtistDisplayRole:
        return t.artistDisplay();
    case PrimaryArtistBrowseIdRole:
        return t.artists.isEmpty() ? QString() : t.artists.first().browseId;
    case AlbumTitleRole:
        return t.album.title;
    case AlbumBrowseIdRole:
        return t.album.browseId;
    case DurationSecondsRole:
        return t.durationSeconds;
    case DurationTextRole:
        return t.durationText.isEmpty() ? formatDuration(t.durationSeconds) : t.durationText;
    case ThumbnailUrlRole:
        return t.thumbnailUrl;
    case ImageSourceRole:
        return artworkSourceFor(t.thumbnailUrl);
    case IsExplicitRole:
        return t.isExplicit;
    case IsVideoRole:
        return t.isVideo;
    case LikeStatusRole:
        return t.likeStatus;
    case SetVideoIdRole:
        return t.setVideoId;
    case PlaylistIdRole:
        return t.playlistId;
    case TrackMapRole: {
        QVariantMap map = t.toVariantMap();
        map.insert(QStringLiteral("imageSource"), artworkSourceFor(t.thumbnailUrl));
        return map;
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> TrackListModel::roleNames() const
{
    return {
        {VideoIdRole, "videoId"},
        {TitleRole, "title"},
        {ArtistDisplayRole, "artistDisplay"},
        {PrimaryArtistBrowseIdRole, "primaryArtistBrowseId"},
        {AlbumTitleRole, "albumTitle"},
        {AlbumBrowseIdRole, "albumBrowseId"},
        {DurationSecondsRole, "durationSeconds"},
        {DurationTextRole, "durationText"},
        {ThumbnailUrlRole, "thumbnailUrl"},
        {ImageSourceRole, "imageSource"},
        {IsExplicitRole, "isExplicit"},
        {IsVideoRole, "isVideo"},
        {LikeStatusRole, "likeStatus"},
        {SetVideoIdRole, "setVideoId"},
        {PlaylistIdRole, "playlistId"},
        {TrackMapRole, "trackMap"},
    };
}

void TrackListModel::setTracks(const QList<TrackItem> &tracks)
{
    beginResetModel();
    m_tracks = tracks;
    endResetModel();
    emit countChanged();
}

void TrackListModel::appendTracks(const QList<TrackItem> &tracks)
{
    if (tracks.isEmpty()) {
        return;
    }
    const int start = m_tracks.size();
    beginInsertRows(QModelIndex(), start, start + tracks.size() - 1);
    m_tracks.append(tracks);
    endInsertRows();
    emit countChanged();
}

void TrackListModel::prependTrack(const TrackItem &track, int maxItems)
{
    if (!track.isValid()) {
        return;
    }
    for (int i = m_tracks.size() - 1; i >= 0; --i) {
        if (m_tracks.at(i).videoId == track.videoId) {
            beginRemoveRows(QModelIndex(), i, i);
            m_tracks.removeAt(i);
            endRemoveRows();
        }
    }
    beginInsertRows(QModelIndex(), 0, 0);
    m_tracks.prepend(track);
    endInsertRows();
    if (maxItems > 0 && m_tracks.size() > maxItems) {
        beginRemoveRows(QModelIndex(), maxItems, m_tracks.size() - 1);
        while (m_tracks.size() > maxItems) {
            m_tracks.removeLast();
        }
        endRemoveRows();
    }
    emit countChanged();
}

void TrackListModel::clear()
{
    if (m_tracks.isEmpty()) {
        return;
    }
    beginResetModel();
    m_tracks.clear();
    endResetModel();
    emit countChanged();
}

void TrackListModel::removeAt(int index)
{
    if (index < 0 || index >= m_tracks.size()) {
        return;
    }
    beginRemoveRows(QModelIndex(), index, index);
    m_tracks.removeAt(index);
    endRemoveRows();
    emit countChanged();
}

void TrackListModel::updateLikeStatus(const QString &videoId, const QString &rating)
{
    for (int i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks.at(i).videoId == videoId) {
            m_tracks[i].likeStatus = rating;
            const QModelIndex idx = createIndex(i, 0);
            emit dataChanged(idx, idx, {LikeStatusRole, TrackMapRole});
        }
    }
}

void TrackListModel::updateTrackArtwork(const QString &videoId, const TrackItem &upgraded)
{
    if (videoId.isEmpty()) {
        return;
    }
    const bool hasGoodThumb = !upgraded.thumbnailUrl.isEmpty()
                              && !InnertubeParser::isVideoThumbnailUrl(upgraded.thumbnailUrl);
    for (int i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks.at(i).videoId != videoId) {
            continue;
        }
        bool changed = false;
        if (hasGoodThumb && m_tracks.at(i).thumbnailUrl != upgraded.thumbnailUrl
            && (m_tracks.at(i).thumbnailUrl.isEmpty()
                || InnertubeParser::isVideoThumbnailUrl(m_tracks.at(i).thumbnailUrl)
                || m_tracks.at(i).isVideo)) {
            m_tracks[i].thumbnailUrl = upgraded.thumbnailUrl;
            changed = true;
        }
        if (m_tracks.at(i).album.title.isEmpty() && !upgraded.album.title.isEmpty()) {
            m_tracks[i].album = upgraded.album;
            changed = true;
        }
        if (m_tracks.at(i).isVideo && !upgraded.isVideo) {
            m_tracks[i].isVideo = false;
            changed = true;
        }
        if (!m_tracks.at(i).isExplicit && upgraded.isExplicit) {
            m_tracks[i].isExplicit = true;
            changed = true;
        }
        if (changed) {
            const QModelIndex idx = createIndex(i, 0);
            emit dataChanged(idx, idx,
                             {ThumbnailUrlRole, ImageSourceRole, AlbumTitleRole, AlbumBrowseIdRole,
                              IsExplicitRole, IsVideoRole, TrackMapRole});
        }
    }
}

QVariantMap TrackListModel::trackMapAt(int index) const
{
    if (index < 0 || index >= m_tracks.size()) {
        return {};
    }
    const TrackItem &t = m_tracks.at(index);
    QVariantMap map = t.toVariantMap();
    map.insert(QStringLiteral("imageSource"), artworkSourceFor(t.thumbnailUrl));
    return map;
}

} // namespace KytMusic
