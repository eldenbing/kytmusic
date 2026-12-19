#pragma once

#include "ytm/YtmTypes.h"

#include <QAbstractListModel>
#include <QList>

namespace KytMusic {

class ShelfListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        StraplineRole,
        BrowseIdRole,
        ParamsRole,
        IsTrackShelfRole,
        ItemsRole,
    };

    explicit ShelfListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setShelves(const QList<HomeShelf> &shelves);
    void appendShelves(const QList<HomeShelf> &shelves);
    void appendItemsToShelf(int shelfIndex, const QList<ShelfItem> &items);
    void clear();
    void updateItemArtwork(const QString &videoId,
                           const QString &thumbnailUrl,
                           bool isVideo,
                           bool isExplicit);
    void updateItemMetadata(const QString &videoId,
                            int durationSeconds,
                            const QString &durationText,
                            const AlbumRef &album);

    const QList<HomeShelf> &shelves() const { return m_shelves; }

signals:
    void countChanged();

private:
    QList<HomeShelf> m_shelves;
};

} // namespace KytMusic
