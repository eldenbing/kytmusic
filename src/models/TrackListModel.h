#pragma once

#include "ytm/YtmTypes.h"

#include <QAbstractListModel>
#include <QList>

namespace KytMusic {

class TrackListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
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
    void updateLikeStatus(const QString &videoId, const QString &rating);
    void updateTrackArtwork(const QString &videoId, const TrackItem &upgraded);

    const QList<TrackItem> &tracks() const { return m_tracks; }
    Q_INVOKABLE QVariantMap trackMapAt(int index) const;

signals:
    void countChanged();

private:
    QList<TrackItem> m_tracks;
};

} // namespace KytMusic
