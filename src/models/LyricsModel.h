#pragma once

#include <QAbstractListModel>

namespace KytMusic {

class PlaybackController;

class LyricsModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        TimeMsRole = Qt::UserRole + 1,
        TextRole,
    };

    explicit LyricsModel(PlaybackController *playback, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void countChanged();

private:
    PlaybackController *m_playback = nullptr;
};

} // namespace KytMusic
