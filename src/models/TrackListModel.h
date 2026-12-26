#pragma once

#include "ytm/YtmTypes.h"

#include <QAbstractListModel>
#include <QList>

namespace KytMusic {

class TrackListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterSortChanged)
    Q_PROPERTY(bool hideVideos READ hideVideos WRITE setHideVideos NOTIFY filterSortChanged)
    Q_PROPERTY(int sortMode READ sortMode WRITE setSortMode NOTIFY filterSortChanged)
    Q_PROPERTY(bool isFilteredOrSorted READ isFilteredOrSorted NOTIFY filterSortChanged)

public:
    enum SortMode {
        DefaultOrder = 0,
        TitleAsc = 1,
        ArtistAsc = 2,
        DurationAsc = 3,
        ReverseOrder = 4,
        Shuffled = 5,
    };
    Q_ENUM(SortMode)

    enum Roles {
        VideoIdRole = Qt::UserRole + 1,
        TitleRole,
        ArtistDisplayRole,
        PrimaryArtistBrowseIdRole,
        AlbumTitleRole,
        AlbumBrowseIdRole,
        DurationSecondsRole,
        DurationTextRole,
        ThumbnailUrlRole,
        ImageSourceRole,
        IsExplicitRole,
        IsVideoRole,
        LikeStatusRole,
        SetVideoIdRole,
        PlaylistIdRole,
        TrackMapRole,
    };

    explicit TrackListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setTracks(const QList<TrackItem> &tracks);
    void appendTracks(const QList<TrackItem> &tracks);
    void prependTrack(const TrackItem &track, int maxItems = 100);
    void clear();
    void removeAt(int index);
    void removeBySetOrVideoId(const QString &setVideoId, const QString &videoId);
    bool moveTrack(int fromIndex, int toIndex);
    void updateLikeStatus(const QString &videoId, const QString &rating);
    void updateTrackArtwork(const QString &videoId, const TrackItem &upgraded);
    void updateTrackMetadata(const QString &videoId, const TrackItem &meta);

    int totalCount() const { return m_sourceTracks.size(); }
    QString filterText() const { return m_filterText; }
    void setFilterText(const QString &text);
    bool hideVideos() const { return m_hideVideos; }
    void setHideVideos(bool hide);
    int sortMode() const { return m_sortMode; }
    void setSortMode(int mode);
    bool isFilteredOrSorted() const { return !m_filterText.trimmed().isEmpty() || m_hideVideos || m_sortMode != DefaultOrder; }
    Q_INVOKABLE void resetFilterAndSort();
    void applyShuffledOrder(const QList<TrackItem> &orderedTracks);

    const QList<TrackItem> &tracks() const { return m_tracks; }
    const QList<TrackItem> &sourceTracks() const { return m_sourceTracks; }
    Q_INVOKABLE QVariantMap trackMapAt(int index) const;

signals:
    void countChanged();
    void filterSortChanged();

private:
    void rebuildVisibleTracks();

    QList<TrackItem> m_sourceTracks;
    QList<TrackItem> m_tracks;
    QStringList m_shuffledOrderIds;
    QString m_filterText;
    bool m_hideVideos = false;
    int m_sortMode = DefaultOrder;
};

} // namespace KytMusic
