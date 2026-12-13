#pragma once

#include <QAbstractListModel>

namespace KytMusic {

class QueueManager;

class QueueModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        VideoIdRole = Qt::UserRole + 1,
        TitleRole,
        ArtistDisplayRole,
        DurationTextRole,
        ThumbnailUrlRole,
        ImageSourceRole,
        IsExplicitRole,
        LikeStatusRole,
        IsCurrentRole,
        IsAutoplayTrackRole,
        IndexRole,
    };

    explicit QueueModel(QueueManager *queue, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void countChanged();

private:
    QueueManager *m_queue = nullptr;
};

} // namespace KytMusic
