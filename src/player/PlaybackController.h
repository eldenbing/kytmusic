#pragma once

#include "ytm/YtmTypes.h"

#include <QColor>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

#include <optional>

namespace KytMusic {

class ArtworkCache;
class AuthManager;
class CacheDatabase;
class DownloadManager;
class InnertubeClient;
class MpvController;
class QueueManager;
class StreamResolver;

class PlaybackController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap currentTrack READ currentTrackVariant NOTIFY currentTrackChanged)
    Q_PROPERTY(bool hasTrack READ hasTrack NOTIFY currentTrackChanged)
    Q_PROPERTY(QColor dominantColor READ dominantColor NOTIFY dominantColorChanged)
    Q_PROPERTY(QString currentArtworkPath READ currentArtworkPath NOTIFY currentArtworkPathChanged)
    Q_PROPERTY(bool resolving READ isResolving NOTIFY resolvingChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorChanged)
    Q_PROPERTY(QString lyricsSource READ lyricsSource NOTIFY lyricsChanged)
    Q_PROPERTY(bool lyricsSynced READ isLyricsSynced NOTIFY lyricsChanged)
    Q_PROPERTY(bool lyricsSearching READ isLyricsSearching NOTIFY lyricsChanged)
    Q_PROPERTY(QString lyricsStatusMessage READ lyricsStatusMessage NOTIFY lyricsChanged)
    Q_PROPERTY(QVariantList lyricsCandidates READ lyricsCandidatesVariant NOTIFY lyricsChanged)
    Q_PROPERTY(int selectedLyricsIndex READ selectedLyricsIndex NOTIFY lyricsChanged)
    Q_PROPERTY(int activeLyricIndex READ activeLyricIndex NOTIFY activeLyricIndexChanged)
    Q_PROPERTY(QVariantList credits READ creditsVariantList NOTIFY creditsChanged)
    Q_PROPERTY(QString creditsSource READ creditsSource NOTIFY creditsChanged)
    Q_PROPERTY(QString creditsTitle READ creditsTitle NOTIFY creditsChanged)
    Q_PROPERTY(bool creditsLoading READ isCreditsLoading NOTIFY creditsChanged)

public:
    PlaybackController(QueueManager *queue,
                       StreamResolver *resolver,
                       MpvController *mpv,
                       InnertubeClient *ytm,
                       ArtworkCache *artwork,
                       CacheDatabase *db,
                       AuthManager *auth = nullptr,
                       QObject *parent = nullptr);
    ~PlaybackController() override;

    QVariantMap currentTrackVariant() const;
    TrackItem currentTrack() const;
    bool hasTrack() const;
    QColor dominantColor() const { return m_dominantColor; }
    QString currentArtworkPath() const { return m_currentArtworkPath; }
    bool isResolving() const { return m_resolving; }
    QString errorMessage() const { return m_errorMessage; }
    QString lyricsSource() const { return m_lyrics.source; }
    bool isLyricsSynced() const { return m_lyrics.synced; }
    bool isLyricsSearching() const { return m_lyricsSearching; }
    QString lyricsStatusMessage() const { return m_lyricsStatusMessage; }
    QVariantList lyricsCandidatesVariant() const;
    int selectedLyricsIndex() const { return m_selectedLyricsIndex; }
    int activeLyricIndex() const { return m_activeLyricIndex; }
    const LyricsData &lyricsData() const { return m_lyrics; }
    QVariantList creditsVariantList() const { return m_credits.toVariantList(); }
    QString creditsSource() const { return m_credits.source; }
    QString creditsTitle() const { return m_credits.title; }
    bool isCreditsLoading() const { return m_creditsLoading; }
    QString relatedBrowseId() const { return m_relatedBrowseId; }

    void restoreSession();

    Q_INVOKABLE void playTrack(const KytMusic::TrackItem &track);
    void playTrackList(const QList<TrackItem> &tracks,
                       int startIndex = 0,
                       const QString &playlistId = QString(),
                       bool preserveOrderInShuffle = false);
    void playTrackListShuffled(const QList<TrackItem> &tracks, const QString &playlistId = QString());
    Q_INVOKABLE void startRadio(const QString &videoId, const QString &playlistId = QString());
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void toggleLikeCurrent();
    Q_INVOKABLE void setTrackRating(const QString &videoId, const QString &rating);
    void setTrackRatingWithOriginal(const QString &videoId, const QString &rating, const QString &originalVideoId);
    QString originalVideoIdFor(const QString &videoId) const;
    Q_INVOKABLE void searchLyricsManually(const QString &title, const QString &artist);
    Q_INVOKABLE void fetchLyricsAlternatives();
    Q_INVOKABLE void selectLyricsCandidate(int index);
    Q_INVOKABLE void ensureCurrentTrackMetadataLoaded();
    Q_INVOKABLE void ensureCreditsLoaded();
    Q_INVOKABLE void clearError();

    void applyManualVersionSelection(const TrackItem &sourceTrack,
                                     const TrackItem &chosenTrack,
                                     bool rememberOverride);
    void clearVersionCaches();
    void setDownloadManager(DownloadManager *downloads) { m_downloads = downloads; }

    static std::optional<TrackItem> findBestExplicitAudioMatch(const TrackItem &original,
                                                               const QList<TrackItem> &candidates);
    static std::optional<TrackItem> findBestOfficialAudioMatch(const TrackItem &original,
                                                               const QList<TrackItem> &candidates,
                                                               bool preferExplicit = true);
    static TrackItem mergeTrackMetadata(const TrackItem &original, const TrackItem &replacement);
    static bool isPrivateOrUploadedTrack(const TrackItem &track);

signals:
    void currentTrackChanged();
    void dominantColorChanged();
    void currentArtworkPathChanged();
    void resolvingChanged();
    void errorChanged();
    void lyricsChanged();
    void activeLyricIndexChanged();
    void creditsChanged();
    void trackStartedNotification(const KytMusic::TrackItem &track, const QString &artPath);
    void relatedBrowseIdChanged(const QString &browseId);
    void trackRatingUpdated(const QString &videoId, const QString &rating);
    void trackRatingSucceeded(const QString &videoId, const QString &originalVideoId, const QString &rating);
    void trackRatingFailed(const QString &videoId,
                           const QString &originalVideoId,
                           const QString &previousRating,
                           const QString &error);
    void trackVersionResolved(const QString &originalVideoId, const KytMusic::TrackItem &upgraded);
    void listeningStatsUpdated();
    void trackNowPlayingForScrobble(const KytMusic::TrackItem &track);
    void trackScrobbleQualified(const KytMusic::TrackItem &track, qint64 startedAtEpoch, int listenedSeconds);

private slots:
    void onCurrentTrackChanged();
    void onTrackFinishedEof();
    void onStreamFailed(const QString &reason);
    void onPlayRequestedWhenStopped();
    void onPositionChanged();
    void onNeedAutoplayContinuation(const QString &lastVideoId, const QString &playlistId);

private:
    void resolveAndLoad(const TrackItem &track, double resumePositionSeconds = 0.0, int startTier = 0);
    void prefetchUpcoming();
    void fetchNextMetadataForTrack(const TrackItem &track);
    void loadLyricsForTrack(const TrackItem &track);
    void loadCreditsForTrack(const TrackItem &track);
    void updateArtworkForTrack(const TrackItem &track);
    TrackItem applyCachedOverrideIfAny(const TrackItem &track);
    void tryResolveExplicitAudioInBackground(const TrackItem &track, quint64 loadGen, double startPos);
    bool isAnonymous() const;
    void startListenSession(const TrackItem &track);
    void flushListenSession(bool finalizing);
    static double playCountThresholdSeconds(int durationSeconds);
    static double scrobbleThresholdSeconds(int durationSeconds);

    struct ActiveListenSession {
        TrackItem track;
        qint64 startedAtEpoch = 0;
        double accumulatedSeconds = 0.0;
        qint64 lastTickMs = 0;
        bool playRecorded = false;
        qint64 dbEventId = -1;
        int lastSavedListenedSeconds = 0;
        bool scrobbleSignaled = false;
        bool nowPlayingSent = false;
    };

    QueueManager *m_queue = nullptr;
    StreamResolver *m_resolver = nullptr;
    MpvController *m_mpv = nullptr;
    InnertubeClient *m_ytm = nullptr;
    ArtworkCache *m_artwork = nullptr;
    CacheDatabase *m_db = nullptr;
    AuthManager *m_auth = nullptr;
    DownloadManager *m_downloads = nullptr;

    bool m_resolving = false;
    bool m_restoringSession = false;
    int m_currentResolveTier = 0;
    quint64 m_loadGeneration = 0;
    double m_pendingStartPosition = 0.0;
    QString m_activeVideoId;
    QString m_activeCpn;
    QString m_errorMessage;
    QString m_lyricsBrowseId;
    QString m_creditsBrowseId;
    QString m_relatedBrowseId;
    QColor m_dominantColor = QColor(QStringLiteral("#2c3242"));
    QString m_currentArtworkPath;
    bool m_lyricsSearching = false;
    QString m_lyricsStatusMessage;
    LyricsData m_lyrics;
    LyricsData m_ytmFallbackLyrics;
    QList<LyricsCandidate> m_lyricsCandidates;
    int m_selectedLyricsIndex = -1;
    int m_activeLyricIndex = -1;

    CreditsData m_credits;
    bool m_creditsLoading = false;
    bool m_creditsRequestedForCurrent = false;
    bool m_nextMetaFetchedForCurrent = false;
    QHash<QString, CreditsData> m_creditsCache;
    QHash<QString, CreditsData> m_streamCreditsCache;

    QHash<QString, TrackItem> m_autoExplicitCache;
    QHash<QString, TrackItem> m_manualVersionOverrides;
    QHash<QString, QString> m_upgradedToOriginalId;
    QSet<QString> m_userChosenVideoIds;
    QSet<QString> m_noExplicitFoundCache;

    QTimer m_watchtimeTimer;
    QTimer m_persistPosTimer;
    QTimer m_listenTrackTimer;
    QTimer m_availabilityTimer;
    QTimer m_prefetchTimer;
    ActiveListenSession m_listenSession;
};

} // namespace KytMusic
