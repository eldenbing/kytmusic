#include "TrackListModel.h"

#include "ytm/InnertubeParser.h"

#include <QHash>
#include <QRandomGenerator>
#include <QUrl>

#include <algorithm>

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
        return !t.durationText.isEmpty() ? t.durationText : (t.durationSeconds > 0 ? formatDuration(t.durationSeconds) : QString());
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
    m_sourceTracks = tracks;
    m_shuffledOrderIds.clear();
    rebuildVisibleTracks();
}

void TrackListModel::appendTracks(const QList<TrackItem> &tracks)
{
    if (tracks.isEmpty()) {
        return;
    }
    if (!isFilteredOrSorted()) {
        const int start = m_tracks.size();
        beginInsertRows(QModelIndex(), start, start + tracks.size() - 1);
        m_sourceTracks.append(tracks);
        m_tracks.append(tracks);
        endInsertRows();
        emit countChanged();
        return;
    }
    m_sourceTracks.append(tracks);
    rebuildVisibleTracks();
}

void TrackListModel::prependTrack(const TrackItem &track, int maxItems)
{
    if (!track.isValid()) {
        return;
    }
    for (int i = m_sourceTracks.size() - 1; i >= 0; --i) {
        if (m_sourceTracks.at(i).videoId == track.videoId) {
            m_sourceTracks.removeAt(i);
        }
    }
    m_sourceTracks.prepend(track);
    if (maxItems > 0 && m_sourceTracks.size() > maxItems) {
        while (m_sourceTracks.size() > maxItems) {
            m_sourceTracks.removeLast();
        }
    }
    rebuildVisibleTracks();
}

void TrackListModel::clear()
{
    if (m_sourceTracks.isEmpty() && m_tracks.isEmpty()) {
        return;
    }
    beginResetModel();
    m_sourceTracks.clear();
    m_tracks.clear();
    m_shuffledOrderIds.clear();
    endResetModel();
    emit countChanged();
}

void TrackListModel::removeAt(int index)
{
    if (index < 0 || index >= m_tracks.size()) {
        return;
    }
    const TrackItem removed = m_tracks.at(index);
    for (int i = 0; i < m_sourceTracks.size(); ++i) {
        const auto &src = m_sourceTracks.at(i);
        if ((!removed.setVideoId.isEmpty() && src.setVideoId == removed.setVideoId)
            || (removed.setVideoId.isEmpty() && src.videoId == removed.videoId)) {
            m_sourceTracks.removeAt(i);
            break;
        }
    }
    beginRemoveRows(QModelIndex(), index, index);
    m_tracks.removeAt(index);
    endRemoveRows();
    emit countChanged();
}

void TrackListModel::removeBySetOrVideoId(const QString &setVideoId, const QString &videoId)
{
    bool removedSource = false;
    for (int i = 0; i < m_sourceTracks.size(); ++i) {
        const auto &src = m_sourceTracks.at(i);
        if ((!setVideoId.isEmpty() && src.setVideoId == setVideoId)
            || (setVideoId.isEmpty() && !videoId.isEmpty() && src.videoId == videoId)) {
            m_sourceTracks.removeAt(i);
            removedSource = true;
            break;
        }
    }
    if (!removedSource) {
        return;
    }
    for (int i = 0; i < m_tracks.size(); ++i) {
        const auto &vis = m_tracks.at(i);
        if ((!setVideoId.isEmpty() && vis.setVideoId == setVideoId)
            || (setVideoId.isEmpty() && !videoId.isEmpty() && vis.videoId == videoId)) {
            beginRemoveRows(QModelIndex(), i, i);
            m_tracks.removeAt(i);
            endRemoveRows();
            break;
        }
    }
    emit countChanged();
}

bool TrackListModel::moveTrack(int fromIndex, int toIndex)
{
    if (isFilteredOrSorted() || fromIndex < 0 || toIndex < 0
        || fromIndex >= m_tracks.size() || toIndex >= m_tracks.size() || fromIndex == toIndex) {
        return false;
    }
    const int destRow = (toIndex > fromIndex) ? (toIndex + 1) : toIndex;
    if (!beginMoveRows(QModelIndex(), fromIndex, fromIndex, QModelIndex(), destRow)) {
        return false;
    }
    m_sourceTracks.move(fromIndex, toIndex);
    m_tracks.move(fromIndex, toIndex);
    endMoveRows();
    return true;
}

void TrackListModel::setFilterText(const QString &text)
{
    if (m_filterText == text) {
        return;
    }
    m_filterText = text;
    emit filterSortChanged();
    rebuildVisibleTracks();
}

void TrackListModel::setHideVideos(bool hide)
{
    if (m_hideVideos == hide) {
        return;
    }
    m_hideVideos = hide;
    emit filterSortChanged();
    rebuildVisibleTracks();
}

void TrackListModel::setSortMode(int mode)
{
    const int clamped = qBound(static_cast<int>(DefaultOrder), mode, static_cast<int>(Shuffled));
    if (clamped == Shuffled) {
        m_sortMode = Shuffled;
        m_shuffledOrderIds.clear();
        m_shuffledOrderIds.reserve(m_sourceTracks.size());
        for (const auto &t : std::as_const(m_sourceTracks)) {
            if (!t.videoId.isEmpty()) {
                m_shuffledOrderIds.append(t.videoId);
            }
        }
        std::shuffle(m_shuffledOrderIds.begin(), m_shuffledOrderIds.end(), *QRandomGenerator::global());
        emit filterSortChanged();
        rebuildVisibleTracks();
        return;
    }
    if (m_sortMode == clamped) {
        return;
    }
    m_sortMode = clamped;
    m_shuffledOrderIds.clear();
    emit filterSortChanged();
    rebuildVisibleTracks();
}

void TrackListModel::applyShuffledOrder(const QList<TrackItem> &orderedTracks)
{
    m_shuffledOrderIds.clear();
    m_shuffledOrderIds.reserve(orderedTracks.size());
    for (const auto &t : orderedTracks) {
        if (!t.videoId.isEmpty()) {
            m_shuffledOrderIds.append(t.videoId);
        }
    }
    m_sortMode = Shuffled;
    emit filterSortChanged();
    rebuildVisibleTracks();
}

void TrackListModel::resetFilterAndSort()
{
    const bool changed = !m_filterText.isEmpty() || m_hideVideos || m_sortMode != DefaultOrder || !m_shuffledOrderIds.isEmpty();
    m_filterText.clear();
    m_hideVideos = false;
    m_sortMode = DefaultOrder;
    m_shuffledOrderIds.clear();
    if (changed) {
        emit filterSortChanged();
        rebuildVisibleTracks();
    }
}

void TrackListModel::rebuildVisibleTracks()
{
    QList<TrackItem> filtered;
    const QString needle = m_filterText.trimmed().toLower();
    if (needle.isEmpty() && !m_hideVideos) {
        filtered = m_sourceTracks;
    } else {
        filtered.reserve(m_sourceTracks.size());
        for (const auto &t : std::as_const(m_sourceTracks)) {
            if (m_hideVideos && t.isVideo) {
                continue;
            }
            if (!needle.isEmpty()
                && !t.title.toLower().contains(needle)
                && !t.artistDisplay().toLower().contains(needle)
                && !t.album.title.toLower().contains(needle)) {
                continue;
            }
            filtered.append(t);
        }
    }

    switch (m_sortMode) {
    case TitleAsc:
        std::stable_sort(filtered.begin(), filtered.end(), [](const TrackItem &a, const TrackItem &b) {
            return QString::compare(a.title, b.title, Qt::CaseInsensitive) < 0;
        });
        break;
    case ArtistAsc:
        std::stable_sort(filtered.begin(), filtered.end(), [](const TrackItem &a, const TrackItem &b) {
            return QString::compare(a.artistDisplay(), b.artistDisplay(), Qt::CaseInsensitive) < 0;
        });
        break;
    case DurationAsc:
        std::stable_sort(filtered.begin(), filtered.end(), [](const TrackItem &a, const TrackItem &b) {
            return a.durationSeconds < b.durationSeconds;
        });
        break;
    case ReverseOrder:
        std::reverse(filtered.begin(), filtered.end());
        break;
    case Shuffled:
        if (!m_shuffledOrderIds.isEmpty()) {
            QHash<QString, int> rank;
            rank.reserve(m_shuffledOrderIds.size());
            for (int i = 0; i < m_shuffledOrderIds.size(); ++i) {
                if (!rank.contains(m_shuffledOrderIds.at(i))) {
                    rank.insert(m_shuffledOrderIds.at(i), i);
                }
            }
            const int fallback = m_shuffledOrderIds.size();
            std::stable_sort(filtered.begin(), filtered.end(), [&rank, fallback](const TrackItem &a, const TrackItem &b) {
                return rank.value(a.videoId, fallback) < rank.value(b.videoId, fallback);
            });
        }
        break;
    case DefaultOrder:
    default:
        break;
    }

    const int oldCount = m_tracks.size();
    if (oldCount > 0) {
        beginRemoveRows(QModelIndex(), 0, oldCount - 1);
        m_tracks.clear();
        endRemoveRows();
    }
    if (!filtered.isEmpty()) {
        beginInsertRows(QModelIndex(), 0, filtered.size() - 1);
        m_tracks = std::move(filtered);
        endInsertRows();
    }
    emit countChanged();
}

void TrackListModel::updateLikeStatus(const QString &videoId, const QString &rating)
{
    for (int i = 0; i < m_sourceTracks.size(); ++i) {
        if (m_sourceTracks.at(i).videoId == videoId) {
            m_sourceTracks[i].likeStatus = rating;
        }
    }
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
    for (int i = 0; i < m_sourceTracks.size(); ++i) {
        if (m_sourceTracks.at(i).videoId != videoId) {
            continue;
        }
        if (hasGoodThumb && m_sourceTracks.at(i).thumbnailUrl != upgraded.thumbnailUrl
            && (m_sourceTracks.at(i).thumbnailUrl.isEmpty()
                || InnertubeParser::isVideoThumbnailUrl(m_sourceTracks.at(i).thumbnailUrl)
                || m_sourceTracks.at(i).isVideo)) {
            m_sourceTracks[i].thumbnailUrl = upgraded.thumbnailUrl;
        }
        if (m_sourceTracks.at(i).album.title.isEmpty() && !upgraded.album.title.isEmpty()) {
            m_sourceTracks[i].album = upgraded.album;
        }
        if (!m_sourceTracks.at(i).isExplicit && upgraded.isExplicit) {
            m_sourceTracks[i].isExplicit = true;
        }
        if (m_sourceTracks.at(i).durationSeconds <= 0 && upgraded.durationSeconds > 0) {
            m_sourceTracks[i].durationSeconds = upgraded.durationSeconds;
            m_sourceTracks[i].durationText = upgraded.durationText.isEmpty()
                                                 ? formatDuration(upgraded.durationSeconds)
                                                 : upgraded.durationText;
        }
    }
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
        if (!m_tracks.at(i).isExplicit && upgraded.isExplicit) {
            m_tracks[i].isExplicit = true;
            changed = true;
        }
        if (m_tracks.at(i).durationSeconds <= 0 && upgraded.durationSeconds > 0) {
            m_tracks[i].durationSeconds = upgraded.durationSeconds;
            m_tracks[i].durationText = upgraded.durationText.isEmpty()
                                           ? formatDuration(upgraded.durationSeconds)
                                           : upgraded.durationText;
            changed = true;
        }
        if (changed) {
            const QModelIndex idx = createIndex(i, 0);
            emit dataChanged(idx, idx,
                             {ThumbnailUrlRole, ImageSourceRole, AlbumTitleRole, AlbumBrowseIdRole,
                              DurationSecondsRole, DurationTextRole, IsExplicitRole, IsVideoRole, TrackMapRole});
        }
    }
}

void TrackListModel::updateTrackMetadata(const QString &videoId, const TrackItem &meta)
{
    if (videoId.isEmpty()) {
        return;
    }
    const QString durText = meta.durationText.isEmpty() && meta.durationSeconds > 0
                                ? formatDuration(meta.durationSeconds)
                                : meta.durationText;
    for (int i = 0; i < m_sourceTracks.size(); ++i) {
        if (m_sourceTracks.at(i).videoId != videoId) {
            continue;
        }
        if (m_sourceTracks.at(i).durationSeconds <= 0 && meta.durationSeconds > 0) {
            m_sourceTracks[i].durationSeconds = meta.durationSeconds;
            m_sourceTracks[i].durationText = durText;
        }
        if (m_sourceTracks.at(i).album.title.isEmpty() && !meta.album.title.isEmpty()) {
            m_sourceTracks[i].album = meta.album;
        }
    }
    for (int i = 0; i < m_tracks.size(); ++i) {
        if (m_tracks.at(i).videoId != videoId) {
            continue;
        }
        bool changed = false;
        if (m_tracks.at(i).durationSeconds <= 0 && meta.durationSeconds > 0) {
            m_tracks[i].durationSeconds = meta.durationSeconds;
            m_tracks[i].durationText = durText;
            changed = true;
        }
        if (m_tracks.at(i).album.title.isEmpty() && !meta.album.title.isEmpty()) {
            m_tracks[i].album = meta.album;
            changed = true;
        }
        if (changed) {
            const QModelIndex idx = createIndex(i, 0);
            emit dataChanged(idx, idx,
                             {DurationSecondsRole, DurationTextRole, AlbumTitleRole, AlbumBrowseIdRole, TrackMapRole});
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
