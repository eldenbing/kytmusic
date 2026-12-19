#include "ShelfListModel.h"

#include "ytm/InnertubeParser.h"

#include <QSet>
#include <QUrl>

namespace KytMusic {

ShelfListModel::ShelfListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int ShelfListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_shelves.size();
}

QVariant ShelfListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_shelves.size()) {
        return {};
    }
    const HomeShelf &shelf = m_shelves.at(index.row());
    switch (role) {
    case TitleRole:
        return shelf.title;
    case StraplineRole:
        return shelf.strapline;
    case BrowseIdRole:
        return shelf.browseId;
    case ParamsRole:
        return shelf.params;
    case IsTrackShelfRole:
        return shelf.isTrackShelf;
    case ItemsRole: {
        QVariantList list;
        list.reserve(shelf.items.size());
        for (const auto &item : shelf.items) {
            QVariantMap m = item.toVariantMap();
            m.insert(QStringLiteral("imageSource"),
                     item.thumbnailUrl.isEmpty()
                         ? QString()
                         : QStringLiteral("image://artwork/%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(item.thumbnailUrl))));
            list.append(m);
        }
        return list;
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> ShelfListModel::roleNames() const
{
    return {
        {TitleRole, "title"},
        {StraplineRole, "strapline"},
        {BrowseIdRole, "browseId"},
        {ParamsRole, "params"},
        {IsTrackShelfRole, "isTrackShelf"},
        {ItemsRole, "items"},
    };
}

void ShelfListModel::setShelves(const QList<HomeShelf> &shelves)
{
    beginResetModel();
    m_shelves = shelves;
    endResetModel();
    emit countChanged();
}

void ShelfListModel::appendShelves(const QList<HomeShelf> &shelves)
{
    if (shelves.isEmpty()) {
        return;
    }
    const int start = m_shelves.size();
    beginInsertRows(QModelIndex(), start, start + shelves.size() - 1);
    m_shelves.append(shelves);
    endInsertRows();
    emit countChanged();
}

void ShelfListModel::appendItemsToShelf(int shelfIndex, const QList<ShelfItem> &items)
{
    if (shelfIndex < 0 || shelfIndex >= m_shelves.size() || items.isEmpty()) {
        return;
    }
    QList<ShelfItem> &dest = m_shelves[shelfIndex].items;
    QSet<QString> existingBrowse;
    QSet<QString> existingVideo;
    for (const auto &it : std::as_const(dest)) {
        if (!it.browseId.isEmpty()) {
            existingBrowse.insert(it.browseId);
        }
        if (!it.videoId.isEmpty()) {
            existingVideo.insert(it.videoId);
        }
    }
    bool added = false;
    for (const auto &it : items) {
        if ((!it.browseId.isEmpty() && existingBrowse.contains(it.browseId))
            || (!it.videoId.isEmpty() && existingVideo.contains(it.videoId))) {
            continue;
        }
        if (!it.browseId.isEmpty()) {
            existingBrowse.insert(it.browseId);
        }
        if (!it.videoId.isEmpty()) {
            existingVideo.insert(it.videoId);
        }
        dest.append(it);
        added = true;
    }
    if (added) {
        const QModelIndex idx = createIndex(shelfIndex, 0);
        emit dataChanged(idx, idx, {ItemsRole});
    }
}

void ShelfListModel::clear()
{
    if (m_shelves.isEmpty()) {
        return;
    }
    beginResetModel();
    m_shelves.clear();
    endResetModel();
    emit countChanged();
}

void ShelfListModel::updateItemArtwork(const QString &videoId,
                                       const QString &thumbnailUrl,
                                       bool isVideo,
                                       bool isExplicit)
{
    if (videoId.isEmpty() || thumbnailUrl.isEmpty()
        || InnertubeParser::isVideoThumbnailUrl(thumbnailUrl)) {
        return;
    }
    for (int sIdx = 0; sIdx < m_shelves.size(); ++sIdx) {
        bool shelfChanged = false;
        auto &items = m_shelves[sIdx].items;
        for (int i = 0; i < items.size(); ++i) {
            if (items.at(i).videoId != videoId) {
                continue;
            }
            if (items.at(i).thumbnailUrl != thumbnailUrl
                && (items.at(i).thumbnailUrl.isEmpty()
                    || InnertubeParser::isVideoThumbnailUrl(items.at(i).thumbnailUrl)
                    || items.at(i).isVideo)) {
                items[i].thumbnailUrl = thumbnailUrl;
                shelfChanged = true;
            }
            if (items.at(i).isVideo && !isVideo) {
                items[i].isVideo = false;
                shelfChanged = true;
            }
            if (!items.at(i).isExplicit && isExplicit) {
                items[i].isExplicit = true;
                shelfChanged = true;
            }
        }
        if (shelfChanged) {
            const QModelIndex idx = createIndex(sIdx, 0);
            emit dataChanged(idx, idx, {ItemsRole});
        }
    }
}

void ShelfListModel::updateItemMetadata(const QString &videoId,
                                        int durationSeconds,
                                        const QString &durationText,
                                        const AlbumRef &album)
{
    if (videoId.isEmpty() || (durationSeconds <= 0 && album.title.isEmpty())) {
        return;
    }
    const QString resolvedDurText = durationText.isEmpty() && durationSeconds > 0
                                        ? formatDuration(durationSeconds)
                                        : durationText;
    for (int sIdx = 0; sIdx < m_shelves.size(); ++sIdx) {
        bool shelfChanged = false;
        auto &items = m_shelves[sIdx].items;
        for (int i = 0; i < items.size(); ++i) {
            if (items.at(i).videoId != videoId) {
                continue;
            }
            if (items.at(i).durationSeconds <= 0 && durationSeconds > 0) {
                items[i].durationSeconds = durationSeconds;
                items[i].durationText = resolvedDurText;
                shelfChanged = true;
            }
            if (items.at(i).album.title.isEmpty() && !album.title.isEmpty()) {
                items[i].album = album;
                shelfChanged = true;
            }
        }
        if (shelfChanged) {
            const QModelIndex idx = createIndex(sIdx, 0);
            emit dataChanged(idx, idx, {ItemsRole});
        }
    }
}

} // namespace KytMusic
