#include "QueueManager.h"

#include "cache/CacheDatabase.h"
#include "kytmusic.h"

#include <QRandomGenerator>
#include <QSet>
#include <algorithm>

namespace KytMusic {

namespace {
constexpr int kMaxRecentShuffleHistory = 30;
constexpr int kMaxPreviousHistory = 100;
}

QueueManager::QueueManager(CacheDatabase *db, QObject *parent)
    : QObject(parent)
    , m_db(db)
{
    m_sleepTimer.setInterval(1000);
    connect(&m_sleepTimer, &QTimer::timeout, this, [this]() {
        if (m_sleepSecondsRemaining <= 1) {
            m_sleepSecondsRemaining = 0;
            m_sleepTimer.stop();
            emit sleepTimerChanged();
            emit sleepTimerExpired();
        } else {
            --m_sleepSecondsRemaining;
            emit sleepTimerChanged();
        }
    });
}

void QueueManager::setActivePlaylistId(const QString &playlistId)
{
    m_playlistId = playlistId;
}

void QueueManager::setLoopPlaylistInShuffle(bool enabled)
{
    m_loopPlaylistInShuffleOverride = enabled;
}

bool QueueManager::effectiveLoopPlaylistInShuffle() const
{
    if (m_loopPlaylistInShuffleOverride.has_value()) {
        return *m_loopPlaylistInShuffleOverride;
    }
    return KytMusicSettings::self()->loopPlaylistInShuffle();
}

void QueueManager::recordPlayedVideoId(const QString &videoId)
{
    if (videoId.isEmpty()) {
        return;
    }
    m_recentVideoIds.removeAll(videoId);
    m_recentVideoIds.append(videoId);
    while (m_recentVideoIds.size() > kMaxRecentShuffleHistory) {
        m_recentVideoIds.removeFirst();
    }
}

void QueueManager::pushPreviousHistory(const TrackItem &track)
{
    if (!track.isValid()) {
        return;
    }
    if (!m_previousHistory.isEmpty() && m_previousHistory.last().videoId == track.videoId) {
        return;
    }
    m_previousHistory.append(track);
    while (m_previousHistory.size() > kMaxPreviousHistory) {
        m_previousHistory.removeFirst();
    }
}

void QueueManager::shuffleRangeAvoidingRecent(int startIdx)
{
    if (startIdx < 0 || startIdx >= m_tracks.size() - 1) {
        return;
    }
    auto *rng = QRandomGenerator::global();
    std::shuffle(m_tracks.begin() + startIdx, m_tracks.end(), *rng);
}

TrackItem QueueManager::currentTrack() const
{
    if (m_currentIndex < 0 || m_currentIndex >= m_tracks.size()) {
        return TrackItem{};
    }
    return m_tracks.at(m_currentIndex);
}

QList<TrackItem> QueueManager::upcomingTracks(int maxCount) const
{
    QList<TrackItem> out;
    if (m_currentIndex < 0) {
        return out;
    }
    for (int i = m_currentIndex + 1; i < m_tracks.size() && out.size() < maxCount; ++i) {
        out.append(m_tracks.at(i));
    }
    return out;
}

bool QueueManager::hasNext() const
{
    if (m_tracks.isEmpty()) {
        return false;
    }
    if (m_repeatMode == RepeatMode::All || m_repeatMode == RepeatMode::One) {
        return true;
    }
    if (m_shuffle && m_tracks.size() > 1 && m_autoplayStartIndex < 0 && effectiveLoopPlaylistInShuffle()) {
        return true;
    }
    return m_currentIndex + 1 < m_tracks.size();
}

bool QueueManager::hasPrevious() const
{
    return !m_tracks.isEmpty();
}

void QueueManager::playNow(const TrackItem &track)
{
    if (!track.isValid()) {
        return;
    }
    playTracks({track}, 0, track.playlistId);
}

void QueueManager::playTracks(const QList<TrackItem> &tracks,
                              int startIndex,
                              const QString &playlistId,
                              bool preserveOrderInShuffle)
{
    if (tracks.isEmpty()) {
        return;
    }
    const TrackItem outgoing = currentTrack();
    const int safeStart = qBound(0, startIndex, tracks.size() - 1);
    m_playlistId = playlistId;
    m_autoplayStartIndex = -1;
    m_unshuffledTracks = tracks;
    m_tracks = tracks;
    m_currentIndex = safeStart;

    if (m_shuffle && !preserveOrderInShuffle && m_tracks.size() > 1) {
        TrackItem active = m_tracks.takeAt(m_currentIndex);
        m_tracks.prepend(std::move(active));
        shuffleRangeAvoidingRecent(1);
        m_currentIndex = 0;
    }

    const TrackItem incoming = currentTrack();
    if (outgoing.isValid() && outgoing.videoId != incoming.videoId) {
        pushPreviousHistory(outgoing);
    }
    recordPlayedVideoId(incoming.videoId);
    emit queueChanged();
    emit currentIndexChanged();
    emit autoplayStateChanged();
    emit currentTrackChanged();
    saveState(0.0);
}

void QueueManager::playTracksShuffled(const QList<TrackItem> &tracks, const QString &playlistId)
{
    if (tracks.isEmpty()) {
        return;
    }
    const TrackItem outgoing = currentTrack();
    const bool shuffleChangedFlag = !m_shuffle;
    m_shuffle = true;
    m_playlistId = playlistId;
    m_autoplayStartIndex = -1;
    m_unshuffledTracks = tracks;
    m_tracks = tracks;

    if (m_tracks.size() > 1) {
        shuffleRangeAvoidingRecent(0);
    }
    m_currentIndex = 0;
    const TrackItem incoming = currentTrack();
    if (outgoing.isValid() && outgoing.videoId != incoming.videoId) {
        pushPreviousHistory(outgoing);
    }
    recordPlayedVideoId(incoming.videoId);

    if (shuffleChangedFlag) {
        emit shuffleChanged();
    }
    emit queueChanged();
    emit currentIndexChanged();
    emit autoplayStateChanged();
    emit currentTrackChanged();
    saveState(0.0);
}

void QueueManager::playNext(const TrackItem &track)
{
    if (!track.isValid()) {
        return;
    }
    if (m_tracks.isEmpty()) {
        playNow(track);
        return;
    }
    const int insertPos = qBound(0, m_currentIndex + 1, m_tracks.size());
    m_tracks.insert(insertPos, track);
    m_unshuffledTracks.append(track);
    emit queueChanged();
    saveState();
}

void QueueManager::enqueue(const TrackItem &track)
{
    if (!track.isValid()) {
        return;
    }
    if (m_tracks.isEmpty()) {
        playNow(track);
        return;
    }
    m_tracks.append(track);
    m_unshuffledTracks.append(track);
    emit queueChanged();
    saveState();
}

void QueueManager::appendTracks(const QList<TrackItem> &tracks)
{
    if (tracks.isEmpty()) {
        return;
    }
    for (const auto &t : tracks) {
        if (t.isValid()) {
            m_tracks.append(t);
            m_unshuffledTracks.append(t);
        }
    }
    emit queueChanged();
    emit autoplayStateChanged();
    saveState();
}

void QueueManager::appendTracksShuffled(const QList<TrackItem> &tracks)
{
    if (tracks.isEmpty()) {
        return;
    }
    QSet<QString> existing;
    existing.reserve(m_tracks.size());
    for (const auto &t : m_tracks) {
        existing.insert(t.videoId);
    }

    auto *rng = QRandomGenerator::global();
    int added = 0;
    const int minInsert = qMax(0, m_currentIndex + 1);
    for (const auto &t : tracks) {
        if (t.isValid() && !existing.contains(t.videoId)) {
            existing.insert(t.videoId);
            m_unshuffledTracks.append(t);
            const int upper = m_tracks.size();
            const int pos = (upper >= minInsert) ? rng->bounded(minInsert, upper + 1) : upper;
            m_tracks.insert(pos, t);
            ++added;
        }
    }
    if (added == 0) {
        return;
    }
    emit queueChanged();
    emit autoplayStateChanged();
    saveState();
}

void QueueManager::appendAutoplayTracks(const QList<TrackItem> &tracks)
{
    if (tracks.isEmpty()) {
        return;
    }
    const int startSlice = m_tracks.size();
    if (m_autoplayStartIndex < 0) {
        m_autoplayStartIndex = startSlice;
    }
    for (const auto &t : tracks) {
        if (t.isValid()) {
            m_tracks.append(t);
            m_unshuffledTracks.append(t);
        }
    }
    if (m_shuffle && m_tracks.size() - startSlice > 1) {
        std::shuffle(m_tracks.begin() + startSlice, m_tracks.end(), *QRandomGenerator::global());
    }
    emit queueChanged();
    emit autoplayStateChanged();
    saveState();
}

void QueueManager::markAsRadioQueue()
{
    m_autoplayStartIndex = m_tracks.isEmpty() ? -1 : 0;
    emit queueChanged();
    emit autoplayStateChanged();
}

void QueueManager::removeAt(int index)
{
    if (index < 0 || index >= m_tracks.size()) {
        return;
    }
    const bool removedCurrent = (index == m_currentIndex);
    const TrackItem removed = m_tracks.takeAt(index);

    for (int i = 0; i < m_unshuffledTracks.size(); ++i) {
        if (m_unshuffledTracks.at(i).videoId == removed.videoId) {
            m_unshuffledTracks.removeAt(i);
            break;
        }
    }

    if (m_tracks.isEmpty()) {
        m_currentIndex = -1;
        m_autoplayStartIndex = -1;
    } else {
        if (m_autoplayStartIndex >= 0) {
            if (index < m_autoplayStartIndex) {
                --m_autoplayStartIndex;
            }
            if (m_autoplayStartIndex >= m_tracks.size()) {
                m_autoplayStartIndex = -1;
            }
        }
        if (index < m_currentIndex) {
            --m_currentIndex;
        } else if (removedCurrent && m_currentIndex >= m_tracks.size()) {
            m_currentIndex = m_tracks.size() - 1;
        }
    }

    emit queueChanged();
    emit currentIndexChanged();
    emit autoplayStateChanged();
    if (removedCurrent) {
        recordPlayedVideoId(currentTrack().videoId);
        emit currentTrackChanged();
    }
    saveState();
}

void QueueManager::move(int fromIndex, int toIndex)
{
    if (fromIndex < 0 || fromIndex >= m_tracks.size()
        || toIndex < 0 || toIndex >= m_tracks.size()
        || fromIndex == toIndex) {
        return;
    }
    m_tracks.move(fromIndex, toIndex);
    if (m_currentIndex == fromIndex) {
        m_currentIndex = toIndex;
    } else if (fromIndex < m_currentIndex && toIndex >= m_currentIndex) {
        --m_currentIndex;
    } else if (fromIndex > m_currentIndex && toIndex <= m_currentIndex) {
        ++m_currentIndex;
    }
    if (m_autoplayStartIndex >= 0) {
        if (fromIndex < m_autoplayStartIndex && toIndex >= m_autoplayStartIndex) {
            --m_autoplayStartIndex;
        } else if (fromIndex >= m_autoplayStartIndex && toIndex < m_autoplayStartIndex) {
            ++m_autoplayStartIndex;
        }
    }
    emit queueChanged();
    emit currentIndexChanged();
    emit autoplayStateChanged();
    saveState();
}

void QueueManager::clear()
{
    m_tracks.clear();
    m_unshuffledTracks.clear();
    m_previousHistory.clear();
    m_currentIndex = -1;
    m_autoplayStartIndex = -1;
    m_playlistId.clear();
    emit queueChanged();
    emit currentIndexChanged();
    emit autoplayStateChanged();
    emit currentTrackChanged();
    saveState(0.0);
}

void QueueManager::jumpTo(int index)
{
    if (index < 0 || index >= m_tracks.size()) {
        return;
    }
    const TrackItem outgoing = currentTrack();
    if (index != m_currentIndex && outgoing.isValid()) {
        pushPreviousHistory(outgoing);
    }
    m_currentIndex = index;
    recordPlayedVideoId(currentTrack().videoId);
    emit currentIndexChanged();
    emit autoplayStateChanged();
    emit currentTrackChanged();
    saveState(0.0);
}

bool QueueManager::advanceNext(bool automaticEof)
{
    if (m_tracks.isEmpty()) {
        return false;
    }

    if (automaticEof && m_repeatMode == RepeatMode::One) {
        emit restartCurrentRequested();
        return true;
    }

    if (m_currentIndex + 1 < m_tracks.size()) {
        pushPreviousHistory(currentTrack());
        ++m_currentIndex;
        recordPlayedVideoId(currentTrack().videoId);
        emit currentIndexChanged();
        emit autoplayStateChanged();
        emit currentTrackChanged();
        saveState(0.0);
        return true;
    }

    if (m_repeatMode == RepeatMode::All || (m_shuffle && m_tracks.size() > 1 && m_autoplayStartIndex < 0 && effectiveLoopPlaylistInShuffle())) {
        const TrackItem justFinished = currentTrack();
        pushPreviousHistory(justFinished);
        if (m_shuffle && m_tracks.size() > 1) {
            shuffleRangeAvoidingRecent(0);
            if (justFinished.isValid() && m_tracks.size() > 1 && m_tracks.first().videoId == justFinished.videoId) {
                const int swapIdx = QRandomGenerator::global()->bounded(1, m_tracks.size());
                m_tracks.swapItemsAt(0, swapIdx);
            }
            emit queueChanged();
        }
        m_currentIndex = 0;
        recordPlayedVideoId(currentTrack().videoId);
        emit currentIndexChanged();
        emit autoplayStateChanged();
        emit currentTrackChanged();
        saveState(0.0);
        return true;
    }

    if (automaticEof) {
        emit needAutoplayContinuation(currentTrack().videoId, m_playlistId);
    }
    return false;
}

bool QueueManager::stepPrevious(double currentPositionSeconds)
{
    if (m_tracks.isEmpty()) {
        return false;
    }

    if (currentPositionSeconds > 3.0) {
        emit restartCurrentRequested();
        return true;
    }

    if (m_currentIndex > 0) {
        --m_currentIndex;
        const QString landedId = currentTrack().videoId;
        if (!m_previousHistory.isEmpty() && m_previousHistory.last().videoId == landedId) {
            m_previousHistory.removeLast();
        }
        recordPlayedVideoId(landedId);
        emit currentIndexChanged();
        emit autoplayStateChanged();
        emit currentTrackChanged();
        saveState(0.0);
        return true;
    }

    if (!m_previousHistory.isEmpty()) {
        TrackItem prev = m_previousHistory.takeLast();
        int existingIdx = -1;
        for (int i = 0; i < m_tracks.size(); ++i) {
            if (m_tracks.at(i).videoId == prev.videoId) {
                existingIdx = i;
                break;
            }
        }
        if (existingIdx > 0) {
            m_tracks.move(existingIdx, 0);
            if (m_autoplayStartIndex >= 0 && existingIdx >= m_autoplayStartIndex) {
                ++m_autoplayStartIndex;
            }
            emit queueChanged();
        } else if (existingIdx < 0) {
            m_tracks.prepend(prev);
            if (m_autoplayStartIndex >= 0) {
                ++m_autoplayStartIndex;
            }
            emit queueChanged();
        }
        m_currentIndex = 0;
        recordPlayedVideoId(prev.videoId);
        emit currentIndexChanged();
        emit autoplayStateChanged();
        emit currentTrackChanged();
        saveState(0.0);
        return true;
    }

    if (m_repeatMode == RepeatMode::All) {
        m_currentIndex = m_tracks.size() - 1;
        recordPlayedVideoId(currentTrack().videoId);
        emit currentIndexChanged();
        emit autoplayStateChanged();
        emit currentTrackChanged();
        saveState(0.0);
        return true;
    }

    emit restartCurrentRequested();
    return true;
}

void QueueManager::setShuffle(bool enabled)
{
    if (m_shuffle == enabled) {
        return;
    }
    m_shuffle = enabled;

    const TrackItem active = currentTrack();
    if (m_shuffle) {
        m_unshuffledTracks = m_tracks;
        // Preserve already-played tracks (0..m_currentIndex) so Previous always works,
        // and truly shuffle only the upcoming slice after the current track.
        if (m_currentIndex >= 0 && m_currentIndex + 1 < m_tracks.size() - 1) {
            shuffleRangeAvoidingRecent(m_currentIndex + 1);
        }
    } else if (!m_unshuffledTracks.isEmpty()) {
        m_tracks = m_unshuffledTracks;
        m_currentIndex = 0;
        if (active.isValid()) {
            for (int i = 0; i < m_tracks.size(); ++i) {
                if (m_tracks.at(i).videoId == active.videoId) {
                    m_currentIndex = i;
                    break;
                }
            }
        }
    }

    emit shuffleChanged();
    emit queueChanged();
    emit currentIndexChanged();
    emit autoplayStateChanged();
    saveState();
}

void QueueManager::toggleShuffle()
{
    setShuffle(!m_shuffle);
}

void QueueManager::setRepeatMode(RepeatMode mode)
{
    if (m_repeatMode == mode) {
        return;
    }
    m_repeatMode = mode;
    emit repeatModeChanged();
    emit queueChanged();
    saveState();
}

void QueueManager::cycleRepeatMode()
{
    switch (m_repeatMode) {
    case RepeatMode::Off:
        setRepeatMode(RepeatMode::All);
        break;
    case RepeatMode::All:
        setRepeatMode(RepeatMode::One);
        break;
    case RepeatMode::One:
        setRepeatMode(RepeatMode::Off);
        break;
    }
}

void QueueManager::setSleepTimerMinutes(int minutes)
{
    if (minutes <= 0) {
        cancelSleepTimer();
        return;
    }
    m_sleepSecondsRemaining = minutes * 60;
    m_sleepTimer.start();
    emit sleepTimerChanged();
}

void QueueManager::cancelSleepTimer()
{
    m_sleepTimer.stop();
    if (m_sleepSecondsRemaining != 0) {
        m_sleepSecondsRemaining = 0;
        emit sleepTimerChanged();
    }
}

void QueueManager::updateTrackRating(const QString &videoId, const QString &rating)
{
    if (videoId.isEmpty()) {
        return;
    }
    auto matchesId = [&videoId](const TrackItem &t) {
        return t.videoId == videoId || (!t.originalVideoId.isEmpty() && t.originalVideoId == videoId);
    };
    bool changed = false;
    for (auto &t : m_tracks) {
        if (matchesId(t)) {
            t.likeStatus = rating;
            changed = true;
        }
    }
    for (auto &t : m_unshuffledTracks) {
        if (matchesId(t)) {
            t.likeStatus = rating;
        }
    }
    if (changed) {
        emit queueChanged();
        if (matchesId(currentTrack())) {
            emit currentTrackMetadataChanged();
        }
        saveState();
    }
}

bool QueueManager::replaceTrackAt(int index, const TrackItem &replacement, bool emitTrackChanged)
{
    if (index < 0 || index >= m_tracks.size() || !replacement.isValid()) {
        return false;
    }
    const QString oldId = m_tracks.at(index).videoId;
    m_tracks[index] = replacement;
    for (int i = 0; i < m_unshuffledTracks.size(); ++i) {
        if (m_unshuffledTracks.at(i).videoId == oldId) {
            m_unshuffledTracks[i] = replacement;
            break;
        }
    }
    emit queueChanged();
    if (emitTrackChanged && index == m_currentIndex) {
        emit currentTrackChanged();
    }
    saveState();
    return true;
}

void QueueManager::saveState(double currentPositionSeconds) const
{
    if (!m_db) {
        return;
    }
    SavedQueueState state;
    state.tracks = m_tracks;
    state.currentIndex = m_currentIndex;
    state.positionSeconds = currentPositionSeconds;
    state.shuffle = m_shuffle;
    state.repeatMode = static_cast<int>(m_repeatMode);
    state.playlistId = m_playlistId;
    m_db->saveQueue(state);
}

double QueueManager::restoreState()
{
    if (!m_db) {
        return 0.0;
    }
    const SavedQueueState state = m_db->loadQueue();
    if (state.tracks.isEmpty()) {
        return 0.0;
    }
    m_tracks = state.tracks;
    m_unshuffledTracks = state.tracks;
    m_currentIndex = qBound(0, state.currentIndex, m_tracks.size() - 1);
    m_shuffle = state.shuffle;
    m_repeatMode = static_cast<RepeatMode>(qBound(0, state.repeatMode, 2));
    m_playlistId = state.playlistId;

    emit queueChanged();
    emit currentIndexChanged();
    emit currentTrackChanged();
    emit shuffleChanged();
    emit repeatModeChanged();
    return state.positionSeconds;
}

} // namespace KytMusic
