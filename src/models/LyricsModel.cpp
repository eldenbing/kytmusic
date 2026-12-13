#include "LyricsModel.h"

#include "player/PlaybackController.h"

namespace KytMusic {

LyricsModel::LyricsModel(PlaybackController *playback, QObject *parent)
    : QAbstractListModel(parent)
    , m_playback(playback)
{
    if (m_playback) {
        connect(m_playback, &PlaybackController::lyricsChanged, this, [this]() {
            beginResetModel();
            endResetModel();
            emit countChanged();
        });
    }
}

int LyricsModel::rowCount(const QModelIndex &parent) const
{
    return (parent.isValid() || !m_playback) ? 0 : m_playback->lyricsData().lines.size();
}

QVariant LyricsModel::data(const QModelIndex &index, int role) const
{
    if (!m_playback || !index.isValid()) {
        return {};
    }
    const auto &lines = m_playback->lyricsData().lines;
    if (index.row() < 0 || index.row() >= lines.size()) {
        return {};
    }
    const LyricLine &line = lines.at(index.row());
    switch (role) {
    case TimeMsRole:
        return line.timeMs;
    case TextRole:
        return line.text;
    default:
        return {};
    }
}

QHash<int, QByteArray> LyricsModel::roleNames() const
{
    return {
        {TimeMsRole, "timeMs"},
        {TextRole, "lyricText"},
    };
}

} // namespace KytMusic
