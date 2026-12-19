#include "QueueModel.h"

#include "player/QueueManager.h"

#include <QUrl>

namespace KytMusic {

QueueModel::QueueModel(QueueManager *queue, QObject *parent)
    : QAbstractListModel(parent)
    , m_queue(queue)
{
    if (m_queue) {
        connect(m_queue, &QueueManager::queueChanged, this, [this]() {
            beginResetModel();
            endResetModel();
            emit countChanged();
        });
        connect(m_queue, &QueueManager::currentIndexChanged, this, [this]() {
            if (rowCount() > 0) {
                emit dataChanged(createIndex(0, 0), createIndex(rowCount() - 1, 0), {IsCurrentRole});
            }
        });
    }
}

int QueueModel::rowCount(const QModelIndex &parent) const
{
    return (parent.isValid() || !m_queue) ? 0 : m_queue->tracks().size();
}

QVariant QueueModel::data(const QModelIndex &index, int role) const
{
    if (!m_queue || !index.isValid() || index.row() < 0 || index.row() >= m_queue->tracks().size()) {
        return {};
    }
    const TrackItem &t = m_queue->tracks().at(index.row());
    switch (role) {
    case VideoIdRole:
        return t.videoId;
    case TitleRole:
        return t.title;
    case ArtistDisplayRole:
        return t.artistDisplay();
    case DurationTextRole:
        return !t.durationText.isEmpty() ? t.durationText : (t.durationSeconds > 0 ? formatDuration(t.durationSeconds) : QString());
    case ThumbnailUrlRole:
        return t.thumbnailUrl;
    case ImageSourceRole:
        return t.thumbnailUrl.isEmpty()
                   ? QString()
                   : QStringLiteral("image://artwork/%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(t.thumbnailUrl)));
    case IsExplicitRole:
        return t.isExplicit;
    case LikeStatusRole:
        return t.likeStatus;
    case IsCurrentRole:
        return index.row() == m_queue->currentIndex();
    case IsAutoplayTrackRole:
        return m_queue->autoplayStartIndex() >= 0 && index.row() >= m_queue->autoplayStartIndex();
    case IndexRole:
        return index.row();
    default:
        return {};
    }
}

QHash<int, QByteArray> QueueModel::roleNames() const
{
    return {
        {VideoIdRole, "videoId"},
        {TitleRole, "title"},
        {ArtistDisplayRole, "artistDisplay"},
        {DurationTextRole, "durationText"},
        {ThumbnailUrlRole, "thumbnailUrl"},
        {ImageSourceRole, "imageSource"},
        {IsExplicitRole, "isExplicit"},
        {LikeStatusRole, "likeStatus"},
        {IsCurrentRole, "isCurrent"},
        {IsAutoplayTrackRole, "isAutoplayTrack"},
        {IndexRole, "queueIndex"},
    };
}

} // namespace KytMusic
