#include "PlaybackController.h"

#include "MpvController.h"
#include "QueueManager.h"
#include "StreamResolver.h"
#include "auth/AuthManager.h"
#include "cache/ArtworkCache.h"
#include "cache/CacheDatabase.h"
#include "cache/DownloadManager.h"
#include "kytmusic.h"
#include "ytm/InnertubeClient.h"
#include "ytm/InnertubeParser.h"
#include "ytm/LyricsParser.h"

#include <QDateTime>
#include <QFileInfo>
#include <QPointer>

#include <algorithm>
#include <memory>

namespace KytMusic {

namespace {

void mergeCreditsFallback(CreditsData &credits, const TrackItem &track, const CreditsData &streamCredits)
{
    auto addMissingRole = [&credits](const QString &role, const QString &val) {
        if (role.trimmed().isEmpty() || val.trimmed().isEmpty()) {
            return;
        }
        const bool exists = std::any_of(credits.entries.cbegin(), credits.entries.cend(),
                                        [&role](const TrackCredit &c) {
                                            return c.role.compare(role, Qt::CaseInsensitive) == 0;
                                        });
        if (!exists) {
            credits.entries.append(TrackCredit{role, val.trimmed()});
        }
    };

    if (credits.title.isEmpty()) {
        credits.title = !streamCredits.title.isEmpty() ? streamCredits.title : track.title;
    }

    if (credits.isEmpty()) {
        credits = streamCredits;
        if (credits.title.isEmpty()) {
            credits.title = track.title;
        }
    } else if (!streamCredits.isEmpty()) {
        for (const auto &entry : streamCredits.entries) {
            if (entry.role.compare(QStringLiteral("Album"), Qt::CaseInsensitive) == 0
                || entry.role.compare(QStringLiteral("Release Date"), Qt::CaseInsensitive) == 0
                || entry.role.compare(QStringLiteral("Source / Label"), Qt::CaseInsensitive) == 0) {
                addMissingRole(entry.role, entry.value);
            }
        }
    }

    addMissingRole(QStringLiteral("Performed by"), track.artistDisplay());
    addMissingRole(QStringLiteral("Album"), track.album.title);
    if (credits.source.isEmpty() && !credits.entries.isEmpty()) {
        credits.source = QStringLiteral("Track Metadata");
    }
}

void insertCappedCredits(QHash<QString, CreditsData> &cache, const QString &videoId, const CreditsData &credits)
{
    if (videoId.isEmpty() || credits.isEmpty()) {
        return;
    }
    if (cache.size() >= 100 && !cache.contains(videoId)) {
        cache.clear();
    }
    cache.insert(videoId, credits);
}

} // namespace

PlaybackController::PlaybackController(QueueManager *queue,
                                       StreamResolver *resolver,
                                       MpvController *mpv,
                                       InnertubeClient *ytm,
                                       ArtworkCache *artwork,
                                       CacheDatabase *db,
                                       AuthManager *auth,
                                       QObject *parent)
    : QObject(parent)
    , m_queue(queue)
    , m_resolver(resolver)
    , m_mpv(mpv)
    , m_ytm(ytm)
    , m_artwork(artwork)
    , m_db(db)
    , m_auth(auth)
{
    connect(m_queue, &QueueManager::currentTrackChanged, this, &PlaybackController::onCurrentTrackChanged);
    connect(m_queue, &QueueManager::currentTrackMetadataChanged, this, &PlaybackController::currentTrackChanged);
    connect(m_queue, &QueueManager::restartCurrentRequested, this, [this]() {
        flushListenSession(true);
        if (currentTrack().isValid()) {
            startListenSession(currentTrack());
        }
        m_mpv->seek(0.0);
        m_mpv->play();
    });
    connect(m_queue, &QueueManager::sleepTimerExpired, m_mpv, &MpvController::pause);
    connect(m_queue, &QueueManager::needAutoplayContinuation, this, &PlaybackController::onNeedAutoplayContinuation);

    connect(m_mpv, &MpvController::trackFinishedEof, this, &PlaybackController::onTrackFinishedEof);
    connect(m_mpv, &MpvController::streamFailed, this, &PlaybackController::onStreamFailed);
    connect(m_mpv, &MpvController::playRequestedWhenStopped, this, &PlaybackController::onPlayRequestedWhenStopped);
    connect(m_mpv, &MpvController::positionChanged, this, &PlaybackController::onPositionChanged);

    if (m_auth) {
        connect(m_auth, &AuthManager::beforeAnonymousModeEntered, this, [this]() {
            flushListenSession(true);
            if (m_queue) {
                m_queue->saveState(m_mpv ? m_mpv->position() : 0.0);
            }
        });
    }

    m_watchtimeTimer.setInterval(30000);
    connect(&m_watchtimeTimer, &QTimer::timeout, this, [this]() {
        if (!isAnonymous() && m_mpv->isPlaying() && KytMusicSettings::self()->syncPlaybackHistory() && !m_activeVideoId.isEmpty()) {
            m_ytm->reportWatchtime(m_activeVideoId, m_activeCpn, m_mpv->position());
        }
    });

    m_persistPosTimer.setInterval(10000);
    connect(&m_persistPosTimer, &QTimer::timeout, this, [this]() {
        if (!isAnonymous() && m_mpv->isPlaying()) {
            m_queue->saveState(m_mpv->position());
        }
    });

    m_listenTrackTimer.setInterval(2000);
    connect(&m_listenTrackTimer, &QTimer::timeout, this, [this]() {
        if (m_mpv && m_mpv->isPlaying()) {
            flushListenSession(false);
        }
    });

    connect(m_mpv, &MpvController::playbackStateChanged, this, [this]() {
        const bool playing = m_mpv && m_mpv->isPlaying();
        if (playing) {
            if (!m_listenSession.track.isValid() && currentTrack().isValid()) {
                startListenSession(currentTrack());
            }
            if (!isAnonymous() && m_listenSession.track.isValid()) {
                m_listenSession.lastTickMs = QDateTime::currentMSecsSinceEpoch();
                if (!m_listenSession.nowPlayingSent) {
                    m_listenSession.nowPlayingSent = true;
                    emit trackNowPlayingForScrobble(m_listenSession.track);
                }
            }
            if (!m_watchtimeTimer.isActive()) {
                m_watchtimeTimer.start();
            }
            if (!m_persistPosTimer.isActive()) {
                m_persistPosTimer.start();
            }
            if (!m_listenTrackTimer.isActive()) {
                m_listenTrackTimer.start();
            }
        } else {
            const bool wasPersisting = m_persistPosTimer.isActive();
            m_watchtimeTimer.stop();
            m_persistPosTimer.stop();
            m_listenTrackTimer.stop();
            flushListenSession(false);
            if (wasPersisting && !isAnonymous() && m_queue && m_mpv
                && m_mpv->playbackState() == MpvController::PlaybackState::Paused) {
                m_queue->saveState(m_mpv->position());
            }
        }
    });

    m_availabilityTimer.setSingleShot(true);

    m_prefetchTimer.setSingleShot(true);
    m_prefetchTimer.setInterval(1200);
    connect(&m_prefetchTimer, &QTimer::timeout, this, &PlaybackController::prefetchUpcoming);
}

PlaybackController::~PlaybackController()
{
    flushListenSession(true);
}

bool PlaybackController::isAnonymous() const
{
    return m_auth && m_auth->isAnonymousMode();
}

QVariantMap PlaybackController::currentTrackVariant() const
{
    return currentTrack().toVariantMap();
}

TrackItem PlaybackController::currentTrack() const
{
    return m_queue ? m_queue->currentTrack() : TrackItem{};
}

bool PlaybackController::hasTrack() const
{
    return currentTrack().isValid();
}

void PlaybackController::restoreSession()
{
    if (!KytMusicSettings::self()->restoreQueueOnStartup()) {
        return;
    }
    m_restoringSession = true;
    const double savedPos = m_queue->restoreState();
    m_restoringSession = false;

    const TrackItem track = m_queue->currentTrack();
    if (track.isValid()) {
        m_pendingStartPosition = savedPos;
        m_nextMetaFetchedForCurrent = false;
        updateArtworkForTrack(track);
    }
}

void PlaybackController::playTrack(const TrackItem &track)
{
    if (!track.isValid()) {
        return;
    }
    m_pendingStartPosition = 0.0;
    m_queue->playNow(track);
}

void PlaybackController::playTrackList(const QList<TrackItem> &tracks,
                                       int startIndex,
                                       const QString &playlistId,
                                       bool preserveOrderInShuffle)
{
    if (tracks.isEmpty()) {
        return;
    }
    m_pendingStartPosition = 0.0;
    m_queue->playTracks(tracks, startIndex, playlistId, preserveOrderInShuffle);
}

void PlaybackController::playTrackListShuffled(const QList<TrackItem> &tracks, const QString &playlistId)
{
    if (tracks.isEmpty()) {
        return;
    }
    m_pendingStartPosition = 0.0;
    m_queue->playTracksShuffled(tracks, playlistId);
}

void PlaybackController::startRadio(const QString &videoId, const QString &playlistId)
{
    if (videoId.isEmpty() && playlistId.isEmpty()) {
        return;
    }
    const QString radioPl = playlistId.isEmpty() ? QStringLiteral("RDAMVM%1").arg(videoId) : playlistId;
    m_ytm->fetchNext(videoId, radioPl, QString(), QString(),
                     [this, radioPl](const NextQueueData &data, const QString &err) {
                         if (!err.isEmpty()) {
                             m_errorMessage = err;
                             emit errorChanged();
                             return;
                         }
                         if (!data.tracks.isEmpty()) {
                             QList<TrackItem> resolvedTracks;
                             resolvedTracks.reserve(data.tracks.size());
                             for (const auto &t : data.tracks) {
                                 resolvedTracks.append(applyCachedOverrideIfAny(t));
                             }
                             playTrackList(resolvedTracks, 0, data.playlistId.isEmpty() ? radioPl : data.playlistId);
                             m_queue->markAsRadioQueue();
                         }
                     });
}

void PlaybackController::next()
{
    m_pendingStartPosition = 0.0;
    if (!m_queue->advanceNext(false)) {
        const bool keepPlaylistShuffle = m_queue->isShuffle()
                                         && m_queue->effectiveLoopPlaylistInShuffle()
                                         && m_queue->autoplayStartIndex() < 0
                                         && !m_queue->activePlaylistId().isEmpty();
        const TrackItem t = currentTrack();
        if (!keepPlaylistShuffle && t.isValid() && KytMusicSettings::self()->autoplayRadio()) {
            onNeedAutoplayContinuation(t.videoId, m_queue->activePlaylistId());
        }
    }
}

void PlaybackController::previous()
{
    m_pendingStartPosition = 0.0;
    m_queue->stepPrevious(m_mpv->position());
}

TrackItem PlaybackController::mergeTrackMetadata(const TrackItem &original, const TrackItem &replacement)
{
    TrackItem merged = replacement;
    const QString rootOrigId = !original.originalVideoId.isEmpty() ? original.originalVideoId : original.videoId;
    if (!rootOrigId.isEmpty() && rootOrigId != merged.videoId) {
        merged.originalVideoId = rootOrigId;
    } else {
        merged.originalVideoId.clear();
    }
    if (merged.setVideoId.isEmpty()) {
        merged.setVideoId = original.setVideoId;
    }
    if (merged.playlistId.isEmpty()) {
        merged.playlistId = original.playlistId;
    }
    if (merged.likeStatus == QStringLiteral("INDIFFERENT")
        && original.likeStatus != QStringLiteral("INDIFFERENT")) {
        merged.likeStatus = original.likeStatus;
    }
    if (merged.thumbnailUrl.isEmpty()
        || (InnertubeParser::isVideoThumbnailUrl(merged.thumbnailUrl)
            && !original.thumbnailUrl.isEmpty()
            && !InnertubeParser::isVideoThumbnailUrl(original.thumbnailUrl))) {
        merged.thumbnailUrl = original.thumbnailUrl;
    }
    if (merged.album.title.isEmpty()) {
        merged.album = original.album;
    }
    if (merged.artists.isEmpty()) {
        merged.artists = original.artists;
    }
    if (merged.durationSeconds <= 0 && original.durationSeconds > 0) {
        merged.durationSeconds = original.durationSeconds;
        merged.durationText = original.durationText;
    }
    return merged;
}

QString PlaybackController::originalVideoIdFor(const QString &videoId) const
{
    if (videoId.isEmpty()) {
        return QString();
    }
    const auto it = m_upgradedToOriginalId.constFind(videoId);
    if (it != m_upgradedToOriginalId.cend() && !it.value().isEmpty() && it.value() != videoId) {
        return it.value();
    }
    const TrackItem cur = currentTrack();
    if (cur.videoId == videoId && !cur.originalVideoId.isEmpty() && cur.originalVideoId != videoId) {
        return cur.originalVideoId;
    }
    if (m_queue) {
        for (const TrackItem &t : m_queue->tracks()) {
            if (t.videoId == videoId && !t.originalVideoId.isEmpty() && t.originalVideoId != videoId) {
                return t.originalVideoId;
            }
        }
    }
    return QString();
}

void PlaybackController::toggleLikeCurrent()
{
    const TrackItem t = currentTrack();
    if (!t.isValid()) {
        return;
    }
    const QString nextRating = (t.likeStatus == QStringLiteral("LIKE")) ? QStringLiteral("INDIFFERENT") : QStringLiteral("LIKE");
    setTrackRatingWithOriginal(t.videoId, nextRating, t.originalVideoId);
}

void PlaybackController::setTrackRating(const QString &videoId, const QString &rating)
{
    setTrackRatingWithOriginal(videoId, rating, QString());
}

void PlaybackController::setTrackRatingWithOriginal(const QString &videoId,
                                                    const QString &rating,
                                                    const QString &originalVideoId)
{
    if (videoId.isEmpty()) {
        return;
    }
    QString origId = (!originalVideoId.isEmpty() && originalVideoId != videoId)
                         ? originalVideoId
                         : originalVideoIdFor(videoId);
    if (origId == videoId) {
        origId.clear();
    }

    QString previousRating = (rating == QStringLiteral("INDIFFERENT"))
                                 ? QStringLiteral("LIKE")
                                 : QStringLiteral("INDIFFERENT");
    bool foundPrev = false;
    const TrackItem cur = currentTrack();
    if (cur.videoId == videoId || (!origId.isEmpty() && cur.videoId == origId)) {
        if (!cur.likeStatus.isEmpty()) {
            previousRating = cur.likeStatus;
            foundPrev = true;
        }
    }
    if (!foundPrev && m_queue) {
        for (const TrackItem &t : m_queue->tracks()) {
            if (t.videoId == videoId || (!origId.isEmpty() && t.videoId == origId)) {
                if (!t.likeStatus.isEmpty()) {
                    previousRating = t.likeStatus;
                    break;
                }
            }
        }
    }

    if (m_queue) {
        m_queue->updateTrackRating(videoId, rating);
        if (!origId.isEmpty()) {
            m_queue->updateTrackRating(origId, rating);
        }
    }
    emit trackRatingUpdated(videoId, rating);
    if (!origId.isEmpty()) {
        emit trackRatingUpdated(origId, rating);
    }

    if (!m_ytm) {
        return;
    }

    QStringList targetIds{videoId};
    if (rating == QStringLiteral("INDIFFERENT") && !origId.isEmpty()) {
        targetIds.append(origId);
    }

    struct RateBatchState {
        int remaining = 0;
        QString firstError;
    };
    auto batch = std::make_shared<RateBatchState>();
    batch->remaining = targetIds.size();

    QPointer<PlaybackController> self(this);
    for (const QString &targetId : std::as_const(targetIds)) {
        m_ytm->rateTrack(targetId, rating, [self, batch, videoId, origId, rating, previousRating](bool ok, const QString &, const QString &err) {
            if (!self) {
                return;
            }
            if (!ok && batch->firstError.isEmpty()) {
                batch->firstError = err.isEmpty() ? QStringLiteral("Failed to update rating on YouTube Music.") : err;
            }
            if (--batch->remaining > 0) {
                return;
            }
            if (!batch->firstError.isEmpty()) {
                self->m_errorMessage = batch->firstError;
                emit self->errorChanged();
                if (self->m_queue) {
                    self->m_queue->updateTrackRating(videoId, previousRating);
                    if (!origId.isEmpty()) {
                        self->m_queue->updateTrackRating(origId, previousRating);
                    }
                }
                emit self->trackRatingFailed(videoId, origId, previousRating, batch->firstError);
            } else {
                emit self->trackRatingSucceeded(videoId, origId, rating);
            }
        });
    }
}

void PlaybackController::togglePlayPause()
{
    if (m_mpv) {
        m_mpv->togglePlayPause();
    }
}

void PlaybackController::clearError()
{
    if (!m_errorMessage.isEmpty()) {
        m_errorMessage.clear();
        emit errorChanged();
    }
}

void PlaybackController::onCurrentTrackChanged()
{
    flushListenSession(true);
    emit currentTrackChanged();
    m_availabilityTimer.stop();
    m_prefetchTimer.stop();
    const TrackItem track = currentTrack();
    if (!track.isValid()) {
        m_listenSession = ActiveListenSession{};
        ++m_loadGeneration;
        m_activeVideoId.clear();
        m_currentResolveTier = 0;
        m_nextMetaFetchedForCurrent = false;
        m_mpv->stop();
        m_lyrics = LyricsData{};
        m_lyricsSearching = false;
        m_lyricsStatusMessage.clear();
        m_activeLyricIndex = -1;
        m_creditsBrowseId.clear();
        m_credits = CreditsData{};
        m_creditsLoading = false;
        m_creditsRequestedForCurrent = false;
        emit lyricsChanged();
        emit activeLyricIndexChanged();
        emit creditsChanged();
        return;
    }

    if (m_restoringSession) {
        m_listenSession = ActiveListenSession{};
        m_currentResolveTier = 0;
        m_activeVideoId = track.videoId;
        m_nextMetaFetchedForCurrent = false;
        clearError();
        return;
    }

    m_currentResolveTier = 0;
    TrackItem effectiveTrack = applyCachedOverrideIfAny(track);
    if (effectiveTrack.videoId != track.videoId && m_queue) {
        m_queue->replaceTrackAt(m_queue->currentIndex(), effectiveTrack, false);
        emit currentTrackChanged();
        emit trackVersionResolved(track.videoId, effectiveTrack);
    }
    m_activeVideoId = effectiveTrack.videoId;
    m_activeCpn = InnertubeClient::generateCpn();
    startListenSession(effectiveTrack);
    clearError();

    m_creditsBrowseId.clear();
    m_creditsLoading = false;
    m_creditsRequestedForCurrent = false;
    if (m_creditsCache.contains(effectiveTrack.videoId)) {
        m_credits = m_creditsCache.value(effectiveTrack.videoId);
    } else {
        m_credits = CreditsData{};
    }
    emit creditsChanged();

    const double startPos = m_pendingStartPosition;
    m_pendingStartPosition = 0.0;

    updateArtworkForTrack(effectiveTrack);
    resolveAndLoad(effectiveTrack, startPos, 0);
    m_nextMetaFetchedForCurrent = true;
    fetchNextMetadataForTrack(effectiveTrack);
    if ((!effectiveTrack.isExplicit && KytMusicSettings::self()->preferExplicitAudio())
        || effectiveTrack.isVideo
        || InnertubeParser::isVideoThumbnailUrl(effectiveTrack.thumbnailUrl)) {
        tryResolveExplicitAudioInBackground(effectiveTrack, m_loadGeneration, startPos);
    }

    if (!isAnonymous()) {
        if (m_db) {
            m_db->recordPlayHistory(effectiveTrack);
        }
        if (KytMusicSettings::self()->syncPlaybackHistory()) {
            m_ytm->reportPlaybackStart(effectiveTrack.videoId, m_activeCpn);
        }
    }
}

void PlaybackController::onPlayRequestedWhenStopped()
{
    if (m_resolving) {
        return;
    }
    const TrackItem track = currentTrack();
    if (!track.isValid()) {
        return;
    }

    m_currentResolveTier = 0;
    TrackItem effectiveTrack = applyCachedOverrideIfAny(track);
    if (effectiveTrack.videoId != track.videoId && m_queue) {
        m_queue->replaceTrackAt(m_queue->currentIndex(), effectiveTrack, false);
        emit currentTrackChanged();
    }
    m_activeVideoId = effectiveTrack.videoId;
    m_activeCpn = InnertubeClient::generateCpn();
    if (m_listenSession.track.videoId != effectiveTrack.videoId) {
        startListenSession(effectiveTrack);
    }
    clearError();

    const double startPos = m_pendingStartPosition;
    m_pendingStartPosition = 0.0;

    resolveAndLoad(effectiveTrack, startPos, 0);
    ensureCurrentTrackMetadataLoaded();
    if (!(m_downloads && m_downloads->isDownloaded(effectiveTrack.videoId))
        && ((!effectiveTrack.isExplicit && KytMusicSettings::self()->preferExplicitAudio())
            || effectiveTrack.isVideo
            || InnertubeParser::isVideoThumbnailUrl(effectiveTrack.thumbnailUrl))) {
        tryResolveExplicitAudioInBackground(effectiveTrack, m_loadGeneration, startPos);
    }

    if (!isAnonymous()) {
        if (m_db) {
            m_db->recordPlayHistory(effectiveTrack);
        }
        if (KytMusicSettings::self()->syncPlaybackHistory()) {
            m_ytm->reportPlaybackStart(effectiveTrack.videoId, m_activeCpn);
        }
    }
}

void PlaybackController::resolveAndLoad(const TrackItem &track, double resumePositionSeconds, int startTier)
{
    m_availabilityTimer.stop();
    m_prefetchTimer.stop();
    const quint64 gen = ++m_loadGeneration;

    const QString targetId = track.videoId;
    const QString localPath = m_downloads ? m_downloads->localFilePath(targetId) : QString();
    if (!localPath.isEmpty()) {
        m_resolving = false;
        emit resolvingChanged();
        m_currentResolveTier = 0;

        ResolvedStream localStream;
        localStream.videoId = targetId;
        localStream.audioUrl = localPath;
        localStream.formatId = QStringLiteral("local");
        localStream.audioCodec = QFileInfo(localPath).suffix().toLower();
        localStream.resolverTier = 0;

        m_mpv->loadStream(localStream, resumePositionSeconds);
        m_prefetchTimer.start();
        emit trackStartedNotification(track, m_currentArtworkPath);
        return;
    }

    m_resolving = true;
    emit resolvingChanged();
    m_mpv->setLoading();

    m_resolver->resolve(targetId,
                        [this, gen, targetId, track, resumePositionSeconds](const ResolvedStream &stream, const QString &err) {
                            if (!stream.credits.isEmpty()) {
                                insertCappedCredits(m_streamCreditsCache, targetId, stream.credits);
                            }
                            if (gen != m_loadGeneration || m_activeVideoId != targetId) {
                                return;
                            }
                            m_resolving = false;
                            emit resolvingChanged();

                            if (m_creditsRequestedForCurrent && !m_creditsLoading && !stream.credits.isEmpty()
                                && (!m_creditsCache.contains(targetId)
                                    || m_credits.source == QStringLiteral("Track Metadata"))) {
                                CreditsData merged = m_credits;
                                mergeCreditsFallback(merged, track, stream.credits);
                                if (merged.source == QStringLiteral("Track Metadata")
                                    && !stream.credits.source.isEmpty()) {
                                    merged.source = stream.credits.source;
                                }
                                if (!merged.isEmpty()) {
                                    m_credits = merged;
                                    insertCappedCredits(m_creditsCache, targetId, merged);
                                    emit creditsChanged();
                                }
                            }

                            if (!err.isEmpty() || !stream.isValid()) {
                                m_errorMessage = err.isEmpty() ? QStringLiteral("Stream resolution failed.") : err;
                                emit errorChanged();
                                m_mpv->stop();
                                return;
                            }

                            m_currentResolveTier = stream.resolverTier;

                            auto startStream = [this, track, stream, resumePositionSeconds]() {
                                m_mpv->loadStream(stream, resumePositionSeconds);
                                m_prefetchTimer.start();
                                emit trackStartedNotification(track, m_currentArtworkPath);
                            };

                            const qint64 now = QDateTime::currentSecsSinceEpoch();
                            if (stream.availableAtEpoch > now) {
                                const qint64 waitSec = qBound(qint64(1), stream.availableAtEpoch - now + 1, qint64(25));
                                m_mpv->setLoading();
                                m_availabilityTimer.disconnect(this);
                                connect(&m_availabilityTimer, &QTimer::timeout, this,
                                        [this, gen, targetId, startStream]() {
                                            if (gen != m_loadGeneration || m_activeVideoId != targetId) {
                                                return;
                                            }
                                            startStream();
                                        });
                                m_availabilityTimer.start(static_cast<int>(waitSec * 1000));
                            } else {
                                startStream();
                            }
                        },
                        startTier);
}

void PlaybackController::prefetchUpcoming()
{
    const auto upcoming = m_queue->upcomingTracks(2);
    if (upcoming.isEmpty()) {
        return;
    }
    QStringList ids;
    ids.reserve(upcoming.size());
    for (const TrackItem &t : upcoming) {
        if (!t.videoId.isEmpty()) {
            ids.append(t.videoId);
        }
    }
    if (!ids.isEmpty()) {
        m_resolver->prefetchQueue(ids);
    }
}

void PlaybackController::onTrackFinishedEof()
{
    flushListenSession(true);
    if (!m_queue->advanceNext(true)) {
        m_mpv->stop();
    }
}

void PlaybackController::onStreamFailed(const QString &reason)
{
    m_availabilityTimer.stop();
    const TrackItem track = currentTrack();
    if (track.isValid() && m_currentResolveTier < static_cast<int>(StreamResolver::ResolveTier::AuthedDefault)) {
        const int nextTier = m_currentResolveTier + 1;
        const double resumePos = m_mpv->position();
        m_resolver->invalidate(track.videoId);
        resolveAndLoad(track, resumePos, nextTier);
        return;
    }

    m_errorMessage = QStringLiteral("Playback error: %1").arg(reason);
    emit errorChanged();
}

void PlaybackController::onPositionChanged()
{
    if (!m_lyrics.synced || m_lyrics.lines.isEmpty()) {
        return;
    }
    const int posMs = static_cast<int>(m_mpv->position() * 1000.0);
    const int idx = LyricsParser::activeLineIndex(m_lyrics.lines, posMs);
    if (idx != m_activeLyricIndex) {
        m_activeLyricIndex = idx;
        emit activeLyricIndexChanged();
    }
}

void PlaybackController::onNeedAutoplayContinuation(const QString &lastVideoId, const QString &playlistId)
{
    if (m_queue && m_queue->isShuffle()
        && m_queue->effectiveLoopPlaylistInShuffle()
        && m_queue->autoplayStartIndex() < 0
        && !m_queue->activePlaylistId().isEmpty()) {
        return;
    }
    if (!KytMusicSettings::self()->autoplayRadio() || lastVideoId.isEmpty()) {
        return;
    }
    const QString radioPl = playlistId.isEmpty() ? QStringLiteral("RDAMVM%1").arg(lastVideoId) : playlistId;
    m_ytm->fetchNext(lastVideoId, radioPl, QString(), QString(),
                     [this, lastVideoId](const NextQueueData &data, const QString &err) {
                         if (!err.isEmpty() || data.tracks.isEmpty()) {
                             return;
                         }
                         QList<TrackItem> toAdd;
                         for (const auto &t : data.tracks) {
                             if (t.videoId != lastVideoId) {
                                 toAdd.append(applyCachedOverrideIfAny(t));
                             }
                         }
                         if (!toAdd.isEmpty()) {
                             const int nextIdx = m_queue->count();
                             m_queue->appendAutoplayTracks(toAdd);
                             m_queue->jumpTo(nextIdx);
                         }
                     });
}

void PlaybackController::fetchNextMetadataForTrack(const TrackItem &track)
{
    m_lyricsBrowseId.clear();
    m_creditsBrowseId.clear();
    m_relatedBrowseId.clear();
    m_ytm->fetchNext(track.videoId, track.playlistId, QString(), QString(),
                     [this, track](const NextQueueData &data, const QString &err) {
                         if (m_activeVideoId != track.videoId) {
                             return;
                         }
                         TrackItem enriched = track;
                         if (err.isEmpty()) {
                             m_lyricsBrowseId = data.lyricsBrowseId;
                             m_creditsBrowseId = data.creditsBrowseId;
                             m_relatedBrowseId = data.relatedBrowseId;
                             emit relatedBrowseIdChanged(m_relatedBrowseId);

                             if (enriched.artists.isEmpty()
                                 || (!enriched.artists.isEmpty() && enriched.artists.first().browseId.isEmpty())
                                 || enriched.album.title.isEmpty()
                                 || enriched.album.browseId.isEmpty()
                                 || enriched.durationSeconds <= 0
                                 || enriched.likeStatus == QStringLiteral("INDIFFERENT")
                                 || enriched.thumbnailUrl.isEmpty()
                                 || InnertubeParser::isVideoThumbnailUrl(enriched.thumbnailUrl)) {
                                 for (const auto &nextTrack : data.tracks) {
                                     if (nextTrack.videoId == track.videoId) {
                                         bool artworkUpgraded = false;
                                         bool metadataUpgraded = false;
                                         if (!nextTrack.thumbnailUrl.isEmpty()
                                             && !InnertubeParser::isVideoThumbnailUrl(nextTrack.thumbnailUrl)
                                             && (enriched.thumbnailUrl.isEmpty()
                                                 || InnertubeParser::isVideoThumbnailUrl(enriched.thumbnailUrl))) {
                                             enriched.thumbnailUrl = nextTrack.thumbnailUrl;
                                             artworkUpgraded = true;
                                         }
                                         if (enriched.artists.isEmpty() && !nextTrack.artists.isEmpty()) {
                                             enriched.artists = nextTrack.artists;
                                             metadataUpgraded = true;
                                         } else if (!enriched.artists.isEmpty()
                                                    && enriched.artists.first().browseId.isEmpty()
                                                    && !nextTrack.artists.isEmpty()
                                                    && !nextTrack.artists.first().browseId.isEmpty()) {
                                             enriched.artists = nextTrack.artists;
                                             metadataUpgraded = true;
                                         }
                                         if (enriched.album.title.isEmpty() && !nextTrack.album.title.isEmpty()) {
                                             enriched.album.title = nextTrack.album.title;
                                             metadataUpgraded = true;
                                         }
                                         if (enriched.album.browseId.isEmpty() && !nextTrack.album.browseId.isEmpty()) {
                                             enriched.album.browseId = nextTrack.album.browseId;
                                             metadataUpgraded = true;
                                         }
                                         if (enriched.durationSeconds <= 0 && nextTrack.durationSeconds > 0) {
                                             enriched.durationSeconds = nextTrack.durationSeconds;
                                             if (enriched.durationText.isEmpty()) {
                                                 enriched.durationText = nextTrack.durationText;
                                             }
                                             metadataUpgraded = true;
                                         }
                                         if (enriched.likeStatus == QStringLiteral("INDIFFERENT")
                                             && nextTrack.likeStatus != QStringLiteral("INDIFFERENT")
                                             && !nextTrack.likeStatus.isEmpty()) {
                                             enriched.likeStatus = nextTrack.likeStatus;
                                             m_queue->updateTrackRating(track.videoId, nextTrack.likeStatus);
                                             emit trackRatingUpdated(track.videoId, nextTrack.likeStatus);
                                         }
                                         if ((artworkUpgraded || metadataUpgraded) && m_queue
                                             && m_queue->currentTrack().videoId == track.videoId) {
                                             m_queue->replaceTrackAt(m_queue->currentIndex(), enriched, false);
                                             if (m_listenSession.track.videoId == enriched.videoId) {
                                                 m_listenSession.track = enriched;
                                             }
                                             if (artworkUpgraded) {
                                                 updateArtworkForTrack(enriched);
                                             }
                                             emit currentTrackChanged();
                                             if (artworkUpgraded) {
                                                 emit trackVersionResolved(track.videoId, enriched);
                                             }
                                         }
                                         break;
                                     }
                                 }
                             }
                         }
                         loadLyricsForTrack(enriched);
                         if (m_creditsRequestedForCurrent && !m_creditsCache.contains(enriched.videoId) && !m_creditsLoading) {
                             loadCreditsForTrack(enriched);
                         }
                     });
}

QVariantList PlaybackController::lyricsCandidatesVariant() const
{
    QVariantList out;
    out.reserve(m_lyricsCandidates.size());
    for (const auto &c : m_lyricsCandidates) {
        out.append(c.toVariantMap());
    }
    return out;
}

void PlaybackController::loadLyricsForTrack(const TrackItem &track)
{
    m_lyrics = LyricsData{};
    m_ytmFallbackLyrics = LyricsData{};
    m_lyricsCandidates.clear();
    m_selectedLyricsIndex = -1;
    m_lyricsSearching = false;
    m_lyricsStatusMessage.clear();
    m_activeLyricIndex = -1;
    emit lyricsChanged();
    emit activeLyricIndexChanged();

    m_ytm->fetchLyrics(track, m_lyricsBrowseId, [this, track](const LyricsLookupResult &res, const QString &) {
        if (m_activeVideoId != track.videoId) {
            return;
        }
        m_lyrics = res.selected;
        m_lyricsCandidates = res.candidates;
        m_selectedLyricsIndex = -1;
        for (const auto &c : m_lyricsCandidates) {
            if (c.id == -1) {
                m_ytmFallbackLyrics = c.data;
                break;
            }
        }
        for (int i = 0; i < m_lyricsCandidates.size(); ++i) {
            if (m_lyricsCandidates.at(i).data.source == m_lyrics.source
                && m_lyricsCandidates.at(i).data.lines == m_lyrics.lines) {
                m_selectedLyricsIndex = i;
                break;
            }
        }
        m_lyricsSearching = false;
        m_lyricsStatusMessage.clear();
        m_activeLyricIndex = m_lyrics.synced
                                 ? LyricsParser::activeLineIndex(m_lyrics.lines, static_cast<int>(m_mpv->position() * 1000.0))
                                 : -1;
        emit lyricsChanged();
        emit activeLyricIndexChanged();
    });
}

void PlaybackController::searchLyricsManually(const QString &title, const QString &artist)
{
    const QString cleanTitle = title.trimmed();
    if (cleanTitle.isEmpty() || !m_ytm) {
        return;
    }
    const TrackItem track = currentTrack();
    const QString targetId = track.videoId;
    m_lyricsSearching = true;
    m_lyricsStatusMessage.clear();
    emit lyricsChanged();

    m_ytm->searchLyricsManual(cleanTitle, artist.trimmed(), track.durationSeconds, m_ytmFallbackLyrics, true,
                              [this, targetId](const LyricsLookupResult &res, const QString &err) {
                                  if (!targetId.isEmpty() && m_activeVideoId != targetId) {
                                      return;
                                  }
                                  m_lyricsSearching = false;
                                  if (!res.candidates.isEmpty()) {
                                      m_lyricsCandidates = res.candidates;
                                  }
                                  if (!res.selected.lines.isEmpty()) {
                                      m_lyrics = res.selected;
                                      m_selectedLyricsIndex = -1;
                                      for (int i = 0; i < m_lyricsCandidates.size(); ++i) {
                                          if (m_lyricsCandidates.at(i).data.source == m_lyrics.source
                                              && m_lyricsCandidates.at(i).data.lines == m_lyrics.lines) {
                                              m_selectedLyricsIndex = i;
                                              break;
                                          }
                                      }
                                      m_lyricsStatusMessage.clear();
                                      m_activeLyricIndex = m_lyrics.synced
                                                               ? LyricsParser::activeLineIndex(m_lyrics.lines, static_cast<int>(m_mpv->position() * 1000.0))
                                                               : -1;
                                  } else {
                                      m_lyricsStatusMessage = err.isEmpty()
                                                                  ? QStringLiteral("No matching lyrics found on LRCLIB.")
                                                                  : err;
                                  }
                                  emit lyricsChanged();
                                  emit activeLyricIndexChanged();
                              });
}

void PlaybackController::fetchLyricsAlternatives()
{
    const TrackItem track = currentTrack();
    if (!track.isValid() || !m_ytm || m_lyricsSearching) {
        return;
    }
    const QString targetId = track.videoId;
    m_lyricsSearching = true;
    m_lyricsStatusMessage.clear();
    emit lyricsChanged();

    m_ytm->searchLyricsManual(track.title, track.artistDisplay(), track.durationSeconds, m_ytmFallbackLyrics, true,
                              [this, targetId](const LyricsLookupResult &res, const QString &) {
                                  if (m_activeVideoId != targetId) {
                                      return;
                                  }
                                  m_lyricsSearching = false;
                                  if (!res.candidates.isEmpty()) {
                                      m_lyricsCandidates = res.candidates;
                                      m_selectedLyricsIndex = -1;
                                      for (int i = 0; i < m_lyricsCandidates.size(); ++i) {
                                          if (m_lyricsCandidates.at(i).data.source == m_lyrics.source
                                              && m_lyricsCandidates.at(i).data.lines == m_lyrics.lines) {
                                              m_selectedLyricsIndex = i;
                                              break;
                                          }
                                      }
                                  }
                                  emit lyricsChanged();
                              });
}

void PlaybackController::selectLyricsCandidate(int index)
{
    if (index < 0 || index >= m_lyricsCandidates.size()) {
        return;
    }
    const LyricsCandidate &cand = m_lyricsCandidates.at(index);
    m_lyrics = cand.data;
    m_selectedLyricsIndex = index;
    m_lyricsStatusMessage.clear();
    m_activeLyricIndex = m_lyrics.synced
                             ? LyricsParser::activeLineIndex(m_lyrics.lines, static_cast<int>(m_mpv->position() * 1000.0))
                             : -1;
    emit lyricsChanged();
    emit activeLyricIndexChanged();
}

void PlaybackController::ensureCurrentTrackMetadataLoaded()
{
    if (m_nextMetaFetchedForCurrent) {
        return;
    }
    const TrackItem track = currentTrack();
    if (!track.isValid()) {
        return;
    }
    m_nextMetaFetchedForCurrent = true;
    fetchNextMetadataForTrack(track);
}

void PlaybackController::ensureCreditsLoaded()
{
    const TrackItem track = currentTrack();
    if (!track.isValid()) {
        return;
    }
    ensureCurrentTrackMetadataLoaded();
    if (m_creditsCache.contains(track.videoId)) {
        m_credits = m_creditsCache.value(track.videoId);
        m_creditsLoading = false;
        emit creditsChanged();
        return;
    }
    m_creditsRequestedForCurrent = true;
    if (!m_creditsLoading) {
        loadCreditsForTrack(track);
    }
}

void PlaybackController::loadCreditsForTrack(const TrackItem &track)
{
    if (!track.isValid() || !m_ytm) {
        return;
    }
    if (m_creditsCache.contains(track.videoId)) {
        m_credits = m_creditsCache.value(track.videoId);
        m_creditsLoading = false;
        emit creditsChanged();
        return;
    }

    const QString targetId = track.videoId;
    const QString browseId = !m_creditsBrowseId.isEmpty()
                                 ? m_creditsBrowseId
                                 : (QStringLiteral("MPTC") + targetId);

    m_creditsLoading = true;
    emit creditsChanged();

    const QPointer<PlaybackController> self(this);
    m_ytm->fetchCredits(browseId, [self, track, targetId](const CreditsData &ytmCredits, const QString &) {
        if (!self || self->m_activeVideoId != targetId) {
            return;
        }
        self->m_creditsLoading = false;

        CreditsData merged = ytmCredits;
        const CreditsData streamCredits = self->m_streamCreditsCache.value(targetId);
        mergeCreditsFallback(merged, track, streamCredits);

        self->m_credits = merged;
        if (!merged.isEmpty() && (!ytmCredits.isEmpty() || !streamCredits.isEmpty() || !self->m_resolving)) {
            insertCappedCredits(self->m_creditsCache, targetId, merged);
        }
        emit self->creditsChanged();
    });
}

void PlaybackController::updateArtworkForTrack(const TrackItem &track)
{
    if (!m_artwork || track.thumbnailUrl.isEmpty()) {
        m_currentArtworkPath.clear();
        m_dominantColor = QColor(QStringLiteral("#2c3242"));
        emit currentArtworkPathChanged();
        emit dominantColorChanged();
        return;
    }

    const QString origUrl = track.thumbnailUrl;
    const QString fetchUrl = ArtworkCache::upgradeArtworkUrl(origUrl, 800);
    m_artwork->fetchArtwork(fetchUrl, [this, origUrl](const QImage &, const QString &localPath, const QColor &dominant) {
        if (currentTrack().thumbnailUrl != origUrl) {
            return;
        }
        m_currentArtworkPath = localPath;
        if (dominant.isValid()) {
            m_dominantColor = dominant;
        }
        emit currentArtworkPathChanged();
        emit dominantColorChanged();
    });
}

bool PlaybackController::isPrivateOrUploadedTrack(const TrackItem &track)
{
    if (!track.isValid() || track.title.trimmed().isEmpty() || track.artists.isEmpty()) {
        return true;
    }
    if (track.playlistId.contains(QStringLiteral("privately_owned"), Qt::CaseInsensitive)
        || track.playlistId.startsWith(QStringLiteral("MLPT"))
        || track.album.browseId.startsWith(QStringLiteral("MLPT"))) {
        return true;
    }
    return false;
}

std::optional<TrackItem> PlaybackController::findBestExplicitAudioMatch(const TrackItem &original,
                                                                          const QList<TrackItem> &candidates)
{
    return findBestOfficialAudioMatch(original, candidates, true);
}

std::optional<TrackItem> PlaybackController::findBestOfficialAudioMatch(const TrackItem &original,
                                                                          const QList<TrackItem> &candidates,
                                                                          bool preferExplicit)
{
    const QString targetTitle = InnertubeParser::normalizeEditionTitle(original.title);
    if (targetTitle.isEmpty() || original.artists.isEmpty()) {
        return std::nullopt;
    }
    const QString targetArtist = InnertubeParser::normalizeArtistName(original.artists.first().name);
    if (targetArtist.isEmpty()) {
        return std::nullopt;
    }

    const bool origNeedsAudioUpgrade = original.isVideo
                                       || InnertubeParser::isVideoThumbnailUrl(original.thumbnailUrl);
    if (!origNeedsAudioUpgrade && !(preferExplicit && !original.isExplicit)) {
        return std::nullopt;
    }

    const QString targetAlbum = InnertubeParser::normalizeEditionTitle(original.album.title);
    const int maxDurDiff = origNeedsAudioUpgrade ? 120 : 25;

    std::optional<TrackItem> best;
    int bestRankScore = -1;

    for (const TrackItem &c : candidates) {
        if (!c.isValid() || c.videoId == original.videoId || c.isVideo) {
            continue;
        }
        // Never downgrade an explicit track to clean
        if (original.isExplicit && !c.isExplicit) {
            continue;
        }
        // When source is already an official non-video song, only upgrade clean -> explicit
        if (!origNeedsAudioUpgrade && !c.isExplicit) {
            continue;
        }
        if (InnertubeParser::normalizeEditionTitle(c.title) != targetTitle) {
            continue;
        }

        bool artistMatches = false;
        for (const ArtistRef &a : c.artists) {
            if (InnertubeParser::normalizeArtistName(a.name) == targetArtist) {
                artistMatches = true;
                break;
            }
        }
        if (!artistMatches) {
            continue;
        }

        int durDiff = 0;
        if (original.durationSeconds > 0 && c.durationSeconds > 0) {
            durDiff = qAbs(c.durationSeconds - original.durationSeconds);
            if (durDiff > maxDurDiff) {
                continue;
            }
        }

        int rank = 10000 - durDiff * 10;
        if (!InnertubeParser::isVideoThumbnailUrl(c.thumbnailUrl)) {
            rank += 2500;
        }
        if (preferExplicit && c.isExplicit) {
            rank += 1200;
        }
        if (!targetAlbum.isEmpty() && InnertubeParser::normalizeEditionTitle(c.album.title) == targetAlbum) {
            rank += 500;
        }
        if (rank > bestRankScore) {
            bestRankScore = rank;
            best = c;
        }
    }
    return best;
}

TrackItem PlaybackController::applyCachedOverrideIfAny(const TrackItem &track)
{
    if (!track.isValid() || m_userChosenVideoIds.contains(track.videoId)) {
        return track;
    }

    if (m_manualVersionOverrides.contains(track.videoId)) {
        TrackItem merged = mergeTrackMetadata(track, m_manualVersionOverrides.value(track.videoId));
        if (!merged.originalVideoId.isEmpty() && merged.originalVideoId != merged.videoId) {
            m_upgradedToOriginalId.insert(merged.videoId, merged.originalVideoId);
        }
        m_userChosenVideoIds.insert(merged.videoId);
        return merged;
    }

    const bool preferExplicit = KytMusicSettings::self()->preferExplicitAudio();
    const bool origNeedsAudioUpgrade = track.isVideo || InnertubeParser::isVideoThumbnailUrl(track.thumbnailUrl);
    const bool needsAutoUpgrade = origNeedsAudioUpgrade || (preferExplicit && !track.isExplicit);

    if (!isAnonymous() && m_db) {
        bool isManual = false;
        if (const auto dbItem = m_db->trackVersionOverride(track.videoId, &isManual)) {
            if (isManual || (needsAutoUpgrade && (!track.isExplicit || dbItem->isExplicit))) {
                TrackItem merged = mergeTrackMetadata(track, *dbItem);
                if (!merged.originalVideoId.isEmpty() && merged.originalVideoId != merged.videoId) {
                    m_upgradedToOriginalId.insert(merged.videoId, merged.originalVideoId);
                }
                if (isManual) {
                    m_userChosenVideoIds.insert(merged.videoId);
                }
                return merged;
            }
        }
    }

    if (needsAutoUpgrade && m_autoExplicitCache.contains(track.videoId)) {
        const auto &cached = m_autoExplicitCache.value(track.videoId);
        if (!track.isExplicit || cached.isExplicit) {
            TrackItem merged = mergeTrackMetadata(track, cached);
            if (!merged.originalVideoId.isEmpty() && merged.originalVideoId != merged.videoId) {
                m_upgradedToOriginalId.insert(merged.videoId, merged.originalVideoId);
            }
            return merged;
        }
    }

    return track;
}

void PlaybackController::tryResolveExplicitAudioInBackground(const TrackItem &track,
                                                             quint64 loadGen,
                                                             double startPos)
{
    if (!m_ytm) {
        return;
    }
    const bool preferExplicit = KytMusicSettings::self()->preferExplicitAudio();
    const bool needsAudioUpgrade = track.isVideo || InnertubeParser::isVideoThumbnailUrl(track.thumbnailUrl);
    if (!needsAudioUpgrade && (!preferExplicit || track.isExplicit)) {
        return;
    }
    if (m_userChosenVideoIds.contains(track.videoId)
        || m_noExplicitFoundCache.contains(track.videoId)
        || isPrivateOrUploadedTrack(track)) {
        return;
    }

    const QString query = InnertubeParser::normalizeEditionTitle(track.title) + QLatin1Char(' ')
                          + track.artists.first().name;
    const QString origId = track.videoId;

    m_ytm->searchTrackVersions(query, InnertubeClient::songsSearchParams(),
                               [this, track, origId, loadGen, startPos, preferExplicit](const QList<TrackItem> &candidates, const QString &err) {
                                   if (!err.isEmpty() || loadGen != m_loadGeneration || m_activeVideoId != origId) {
                                       return;
                                   }
                                   const auto match = findBestOfficialAudioMatch(track, candidates, preferExplicit);
                                   if (!match.has_value()) {
                                       m_noExplicitFoundCache.insert(origId);
                                       return;
                                   }

                                   const TrackItem upgraded = mergeTrackMetadata(track, *match);
                                   if (!upgraded.originalVideoId.isEmpty() && upgraded.originalVideoId != upgraded.videoId) {
                                       m_upgradedToOriginalId.insert(upgraded.videoId, upgraded.originalVideoId);
                                   }
                                   m_autoExplicitCache.insert(origId, upgraded);
                                   if (!isAnonymous() && m_db) {
                                       m_db->saveTrackVersionOverride(origId, upgraded, false);
                                   }

                                   const double resumePos = m_mpv && m_mpv->isPlaying() ? m_mpv->position() : startPos;
                                   if (m_queue && m_queue->currentTrack().videoId == origId) {
                                       m_queue->replaceTrackAt(m_queue->currentIndex(), upgraded, false);
                                   }
                                   if (m_listenSession.track.videoId == origId) {
                                       m_listenSession.track = upgraded;
                                   }
                                   m_activeVideoId = upgraded.videoId;
                                   emit currentTrackChanged();
                                   emit trackVersionResolved(origId, upgraded);
                                   updateArtworkForTrack(upgraded);
                                   resolveAndLoad(upgraded, resumePos, 0);
                                   fetchNextMetadataForTrack(upgraded);
                               });
}

void PlaybackController::applyManualVersionSelection(const TrackItem &sourceTrack,
                                                       const TrackItem &chosenTrack,
                                                       bool rememberOverride)
{
    if (!chosenTrack.isValid()) {
        return;
    }

    m_userChosenVideoIds.insert(chosenTrack.videoId);
    const TrackItem merged = mergeTrackMetadata(sourceTrack, chosenTrack);
    if (!merged.originalVideoId.isEmpty() && merged.originalVideoId != merged.videoId) {
        m_upgradedToOriginalId.insert(merged.videoId, merged.originalVideoId);
    }
    if (!sourceTrack.videoId.isEmpty()) {
        m_manualVersionOverrides.insert(sourceTrack.videoId, merged);
        if (rememberOverride && !isAnonymous() && m_db) {
            m_db->saveTrackVersionOverride(sourceTrack.videoId, merged, true);
        }
    }

    const TrackItem cur = currentTrack();
    if (cur.isValid() && !sourceTrack.videoId.isEmpty() && cur.videoId == sourceTrack.videoId) {
        const TrackItem activeMerged = mergeTrackMetadata(cur, merged);
        if (!activeMerged.originalVideoId.isEmpty() && activeMerged.originalVideoId != activeMerged.videoId) {
            m_upgradedToOriginalId.insert(activeMerged.videoId, activeMerged.originalVideoId);
        }
        m_userChosenVideoIds.insert(activeMerged.videoId);
        m_currentResolveTier = 0;
        m_pendingStartPosition = 0.0;
        if (m_queue) {
            m_queue->replaceTrackAt(m_queue->currentIndex(), activeMerged, false);
        }
        flushListenSession(true);
        m_activeVideoId = activeMerged.videoId;
        m_activeCpn = InnertubeClient::generateCpn();
        startListenSession(activeMerged);
        clearError();
        emit currentTrackChanged();
        emit trackVersionResolved(sourceTrack.videoId, activeMerged);
        updateArtworkForTrack(activeMerged);
        resolveAndLoad(activeMerged, 0.0, 0);
        fetchNextMetadataForTrack(activeMerged);
        return;
    }

    if (!sourceTrack.videoId.isEmpty()) {
        emit trackVersionResolved(sourceTrack.videoId, merged);
    }
    playTrack(merged);
}

void PlaybackController::clearVersionCaches()
{
    m_autoExplicitCache.clear();
    m_noExplicitFoundCache.clear();
    m_upgradedToOriginalId.clear();
    m_creditsCache.clear();
    m_streamCreditsCache.clear();
    if (m_db) {
        m_db->clearTrackVersionOverrides(true);
    }
}

double PlaybackController::playCountThresholdSeconds(int durationSeconds)
{
    return (durationSeconds > 0) ? qMin(30.0, durationSeconds * 0.5) : 30.0;
}

double PlaybackController::scrobbleThresholdSeconds(int durationSeconds)
{
    return (durationSeconds > 0) ? qMin(240.0, durationSeconds * 0.5) : 30.0;
}

void PlaybackController::startListenSession(const TrackItem &track)
{
    m_listenSession = ActiveListenSession{};
    if (!track.isValid() || isAnonymous()) {
        return;
    }
    m_listenSession.track = track;
    m_listenSession.startedAtEpoch = QDateTime::currentSecsSinceEpoch();
    if (m_mpv && m_mpv->isPlaying()) {
        m_listenSession.lastTickMs = QDateTime::currentMSecsSinceEpoch();
        m_listenSession.nowPlayingSent = true;
        emit trackNowPlayingForScrobble(track);
    }
}

void PlaybackController::flushListenSession(bool finalizing)
{
    if (!m_listenSession.track.isValid() || isAnonymous()) {
        if (finalizing) {
            m_listenSession = ActiveListenSession{};
        } else {
            m_listenSession.lastTickMs = 0;
        }
        return;
    }

    if (m_listenSession.lastTickMs > 0) {
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        const double deltaSec = qBound(0.0, (nowMs - m_listenSession.lastTickMs) / 1000.0, 5.0);
        m_listenSession.accumulatedSeconds += deltaSec;
        m_listenSession.lastTickMs = finalizing ? 0 : nowMs;
    }

    const int dur = m_listenSession.track.durationSeconds > 0
                        ? m_listenSession.track.durationSeconds
                        : static_cast<int>(m_mpv ? m_mpv->duration() : 0.0);

    if (!m_listenSession.playRecorded && m_listenSession.accumulatedSeconds >= playCountThresholdSeconds(dur)) {
        PlayEventRecord ev;
        ev.videoId = m_listenSession.track.videoId;
        ev.title = m_listenSession.track.title;
        ev.artist = m_listenSession.track.artistDisplay();
        ev.artistBrowseId = m_listenSession.track.artists.isEmpty()
                                ? QString()
                                : m_listenSession.track.artists.first().browseId;
        ev.album = m_listenSession.track.album.title;
        ev.albumBrowseId = m_listenSession.track.album.browseId;
        ev.thumbnailUrl = m_listenSession.track.thumbnailUrl;
        ev.durationSeconds = dur;
        ev.listenedSeconds = qMax(1, qRound(m_listenSession.accumulatedSeconds));
        ev.playedAtEpoch = m_listenSession.startedAtEpoch;

        if (m_db) {
            m_listenSession.dbEventId = m_db->recordPlayEvent(ev);
        }
        m_listenSession.playRecorded = true;
        m_listenSession.lastSavedListenedSeconds = ev.listenedSeconds;
        emit listeningStatsUpdated();
    } else if (m_listenSession.playRecorded && m_listenSession.dbEventId > 0) {
        const int listened = qMax(1, qRound(m_listenSession.accumulatedSeconds));
        if (m_db && (finalizing || listened - m_listenSession.lastSavedListenedSeconds >= 10)) {
            m_db->updatePlayEventListenedSeconds(m_listenSession.dbEventId, listened);
            m_listenSession.lastSavedListenedSeconds = listened;
            if (finalizing) {
                emit listeningStatsUpdated();
            }
        }
    }

    if (!m_listenSession.scrobbleSignaled && (dur <= 0 || dur >= 30)
        && m_listenSession.accumulatedSeconds >= scrobbleThresholdSeconds(dur)) {
        m_listenSession.scrobbleSignaled = true;
        emit trackScrobbleQualified(m_listenSession.track,
                                    m_listenSession.startedAtEpoch,
                                    qMax(1, qRound(m_listenSession.accumulatedSeconds)));
    }

    if (finalizing) {
        m_listenSession = ActiveListenSession{};
    }
}

} // namespace KytMusic
