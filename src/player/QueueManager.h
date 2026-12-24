#pragma once

#include "ytm/YtmTypes.h"

#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>

#include <optional>

namespace KytMusic {

class CacheDatabase;

class QueueManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(int count READ count NOTIFY queueChanged)
    Q_PROPERTY(bool shuffle READ isShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(RepeatMode repeatMode READ repeatMode WRITE setRepeatMode NOTIFY repeatModeChanged)
    Q_PROPERTY(bool hasNext READ hasNext NOTIFY queueChanged)
    Q_PROPERTY(bool hasPrevious READ hasPrevious NOTIFY queueChanged)
    Q_PROPERTY(int sleepTimerRemainingSeconds READ sleepTimerRemainingSeconds NOTIFY sleepTimerChanged)
    Q_PROPERTY(bool autoplayRadioActive READ isAutoplayRadioActive NOTIFY autoplayStateChanged)
    Q_PROPERTY(int autoplayStartIndex READ autoplayStartIndex NOTIFY autoplayStateChanged)

public:
    enum class RepeatMode {
        Off = 0,
        All = 1,
        One = 2
    };
    Q_ENUM(RepeatMode)

    explicit QueueManager(CacheDatabase *db = nullptr, QObject *parent = nullptr);

    int currentIndex() const { return m_currentIndex; }
    int count() const { return m_tracks.size(); }
    bool isShuffle() const { return m_shuffle; }
    RepeatMode repeatMode() const { return m_repeatMode; }
    QString activePlaylistId() const { return m_playlistId; }
    void setActivePlaylistId(const QString &playlistId);
    bool isAutoplayRadioActive() const { return m_autoplayStartIndex >= 0 && m_currentIndex >= m_autoplayStartIndex; }
    int autoplayStartIndex() const { return m_autoplayStartIndex; }

    void setLoopPlaylistInShuffle(bool enabled);
    bool effectiveLoopPlaylistInShuffle() const;

    const QList<TrackItem> &tracks() const { return m_tracks; }
    TrackItem currentTrack() const;
    QList<TrackItem> upcomingTracks(int maxCount = 2) const;

    bool hasNext() const;
    bool hasPrevious() const;

    Q_INVOKABLE void playNow(const KytMusic::TrackItem &track);
    void playTracks(const QList<TrackItem> &tracks,
                    int startIndex = 0,
                    const QString &playlistId = QString(),
                    bool preserveOrderInShuffle = false);
    void playTracksShuffled(const QList<TrackItem> &tracks, const QString &playlistId = QString());
    void playNext(const TrackItem &track);
    void enqueue(const TrackItem &track);
    void appendTracks(const QList<TrackItem> &tracks);
    void appendTracksShuffled(const QList<TrackItem> &tracks);
    void appendAutoplayTracks(const QList<TrackItem> &tracks);
    void markAsRadioQueue();
    bool replaceTrackAt(int index, const TrackItem &replacement, bool emitTrackChanged = false);
    Q_INVOKABLE void removeAt(int index);
    Q_INVOKABLE void move(int fromIndex, int toIndex);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void jumpTo(int index);

    Q_INVOKABLE bool advanceNext(bool automaticEof = false);
    Q_INVOKABLE bool stepPrevious(double currentPositionSeconds);

    Q_INVOKABLE void setShuffle(bool enabled);
    Q_INVOKABLE void toggleShuffle();
    Q_INVOKABLE void setRepeatMode(RepeatMode mode);
    Q_INVOKABLE void cycleRepeatMode();

    int sleepTimerRemainingSeconds() const { return m_sleepSecondsRemaining; }
    Q_INVOKABLE void setSleepTimerMinutes(int minutes);
    Q_INVOKABLE void cancelSleepTimer();

    void updateTrackRating(const QString &videoId, const QString &rating);

    void saveState(double currentPositionSeconds = 0.0) const;
    double restoreState();

signals:
    void queueChanged();
    void currentIndexChanged();
    void currentTrackChanged();
    void currentTrackMetadataChanged();
    void shuffleChanged();
    void repeatModeChanged();
    void sleepTimerChanged();
    void sleepTimerExpired();
    void autoplayStateChanged();
    void restartCurrentRequested();
    void needAutoplayContinuation(const QString &lastVideoId, const QString &playlistId);

private:
    void recordPlayedVideoId(const QString &videoId);
    void pushPreviousHistory(const TrackItem &track);
    void shuffleRangeAvoidingRecent(int startIdx);

    QList<TrackItem> m_tracks;
    QList<TrackItem> m_unshuffledTracks;
    QList<TrackItem> m_previousHistory;
    QStringList m_recentVideoIds;
    int m_currentIndex = -1;
    int m_autoplayStartIndex = -1;
    bool m_shuffle = false;
    RepeatMode m_repeatMode = RepeatMode::Off;
    std::optional<bool> m_loopPlaylistInShuffleOverride;
    QString m_playlistId;
    CacheDatabase *m_db = nullptr;

    QTimer m_sleepTimer;
    int m_sleepSecondsRemaining = 0;
};

} // namespace KytMusic
