#include "AppController.h"

#include "auth/AuthManager.h"
#include "cache/ArtworkCache.h"
#include "cache/CacheDatabase.h"
#include "cache/DownloadManager.h"
#include "kytmusic.h"
#include "models/LyricsModel.h"
#include "models/QueueModel.h"
#include "models/ShelfListModel.h"
#include "models/TrackListModel.h"
#include "player/MpvController.h"
#include "player/PlaybackController.h"
#include "player/QueueManager.h"
#include "player/StreamResolver.h"
#include "ytm/DiscoveryHelper.h"
#include "ytm/InnertubeClient.h"
#include "ytm/InnertubeParser.h"
#include "ytm/LyricsParser.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QLocale>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <memory>

namespace KytMusic {

AppController::AppController(AuthManager *auth,
                             CacheDatabase *db,
                             ArtworkCache *artwork,
                             InnertubeClient *ytm,
                             StreamResolver *resolver,
                             MpvController *mpv,
                             QueueManager *queue,
                             PlaybackController *playback,
                             QObject *parent)
    : QObject(parent)
    , m_auth(auth)
    , m_db(db)
    , m_artwork(artwork)
    , m_ytm(ytm)
    , m_resolver(resolver)
    , m_mpv(mpv)
    , m_queue(queue)
    , m_playback(playback)
    , m_homeModel(new ShelfListModel(this))
    , m_searchTracksModel(new TrackListModel(this))
    , m_searchVideosModel(new TrackListModel(this))
    , m_searchShelvesModel(new ShelfListModel(this))
    , m_libraryTracksModel(new TrackListModel(this))
    , m_libraryShelvesModel(new ShelfListModel(this))
    , m_detailTracksModel(new TrackListModel(this))
    , m_detailShelvesModel(new ShelfListModel(this))
    , m_relatedModel(new ShelfListModel(this))
    , m_queueModel(new QueueModel(queue, this))
    , m_lyricsModel(new LyricsModel(playback, this))
    , m_discoverHistoryModel(new TrackListModel(this))
{
    connect(m_auth, &AuthManager::authStateChanged, this, [this]() {
        if (m_resolver) {
            m_resolver->clearCache();
        }
        m_searchCache.clear();
        m_searchCacheOrder.clear();
        m_knownSavedVideoIds.clear();
        m_knownSavedKeys.clear();
        m_cachedLikedTracks.clear();
        m_likedSongsCached = false;
        m_playlistTracksCache.clear();
        m_remoteAlbums.clear();
        resetArtworkEnrichmentQueue();
        m_artworkLookupAttempted.clear();
        emit searchHistoryChanged();
        emit pinnedPlaylistsChanged();
        rebuildLibraryAlbums();
        if (m_auth) {
            const bool anon = m_auth->isAnonymousMode();
            if (anon != m_lastAnonymousMode) {
                m_lastAnonymousMode = anon;
                if (anon) {
                    emit statusToastRequested(QStringLiteral("Anonymous mode — browsing & listening won't be saved"));
                } else {
                    const QString msg = m_auth->isSignedIn()
                                            ? QStringLiteral("Switched back to %1").arg(m_auth->activeAccountLabel())
                                            : QStringLiteral("Exited Anonymous mode");
                    emit statusToastRequested(msg);
                }
            }
        }
        loadHome();
        refreshUserPlaylists();
        if (m_libraryEverLoaded) {
            loadLibraryTab(m_activeLibraryTab);
        }
    });
    connect(m_auth, &AuthManager::sessionExpiredNotice, this, [this](const QString &msg) {
        emit statusToastRequested(msg);
    });
    m_diagnosticsTimer.setSingleShot(true);
    m_diagnosticsTimer.setInterval(1000);
    connect(&m_diagnosticsTimer, &QTimer::timeout, this, &AppController::diagnosticsChanged);
    connect(m_artwork, &ArtworkCache::artworkReady, this, [this]() {
        if (!m_diagnosticsTimer.isActive()) {
            m_diagnosticsTimer.start();
        }
    });
    connect(m_playback, &PlaybackController::relatedBrowseIdChanged, this, [this](const QString &browseId) {
        m_pendingRelatedBrowseId = browseId;
        m_relatedLoadedForCurrent = false;
        m_relatedModel->clear();
    });
    connect(m_playback, &PlaybackController::trackRatingUpdated, this, [this](const QString &videoId, const QString &rating) {
        m_searchTracksModel->updateLikeStatus(videoId, rating);
        m_searchVideosModel->updateLikeStatus(videoId, rating);
        m_libraryTracksModel->updateLikeStatus(videoId, rating);
        m_detailTracksModel->updateLikeStatus(videoId, rating);
        m_discoverHistoryModel->updateLikeStatus(videoId, rating);
        if (rating == QLatin1String("LIKE") && !videoId.isEmpty()) {
            m_knownSavedVideoIds.insert(videoId);
        }
    });
    connect(m_playback, &PlaybackController::trackVersionResolved, this,
            [this](const QString &originalVideoId, const TrackItem &upgraded) {
                if (!originalVideoId.isEmpty() && !upgraded.thumbnailUrl.isEmpty()
                    && !InnertubeParser::isVideoThumbnailUrl(upgraded.thumbnailUrl)) {
                    m_resolvedTrackOverrides.insert(originalVideoId, upgraded);
                }
                applyResolvedArtworkToModels(originalVideoId, upgraded);
            });
    connect(m_playback, &PlaybackController::listeningStatsUpdated, this, [this]() {
        loadListeningStats();
    });
}

void AppController::startup()
{
    refreshPinnedPlaylists();
    rebuildLibraryAlbums();
    m_playback->restoreSession();
    if (!m_auth || !m_auth->isInitializing()) {
        loadHome();
        refreshUserPlaylists();
    }
    QTimer::singleShot(2500, this, &AppController::checkYtDlp);
}

void AppController::setDownloadManager(DownloadManager *downloads)
{
    if (m_downloads == downloads) {
        return;
    }
    m_downloads = downloads;
    if (!m_downloads) {
        return;
    }
    connect(m_downloads, &DownloadManager::downloadToastRequested,
            this, &AppController::statusToastRequested);
    connect(m_downloads, &DownloadManager::downloadsChanged, this, [this]() {
        if (m_activeLibraryTab == 6 && m_downloads) {
            m_libraryTracksModel->setTracks(m_downloads->completedTracks());
            emit libraryStateChanged();
        }
    });
}

QString AppController::artworkUrlFor(const QString &url) const
{
    if (url.isEmpty()) {
        return QString();
    }
    return QStringLiteral("image://artwork/%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(url)));
}

QString AppController::highResArtworkUrlFor(const QString &url) const
{
    return artworkUrlFor(ArtworkCache::upgradeArtworkUrl(url, 800));
}

QStringList AppController::searchHistory() const
{
    if (m_auth && m_auth->isAnonymousMode()) {
        return {};
    }
    return m_db ? m_db->recentSearchQueries(15) : QStringList{};
}

QString AppController::artworkCacheSize() const
{
    const qint64 bytes = m_artwork ? m_artwork->totalCacheBytes() : 0;
    return QLocale().formattedDataSize(bytes);
}

void AppController::loadHome(const QString &params)
{
    const quint64 reqId = ++m_homeReqId;
    m_homeParams = params;
    m_homeContinuation.clear();
    m_homeError.clear();
    m_homeLoading = true;
    emit homeStateChanged();

    m_ytm->fetchHome(params, QString(), [this, reqId](const HomePageData &data, const QString &err) {
        if (reqId != m_homeReqId) {
            return;
        }
        m_homeLoading = false;
        if (!err.isEmpty()) {
            m_homeError = err;
            emit homeStateChanged();
            return;
        }
        m_homeChips.clear();
        for (const auto &c : data.chips) {
            m_homeChips.append(c.toVariantMap());
        }
        QList<HomeShelf> shelves = data.shelves;
        applyCachedArtworkOverrides(shelves);
        applyCachedMetadata(shelves);
        m_homeModel->setShelves(shelves);
        m_homeContinuation = data.continuation;
        emit homeStateChanged();
        resetArtworkEnrichmentQueue();
        enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
        enqueueMissingDurationEnrichment(shelves);

        if (!m_homeContinuation.isEmpty() && m_homeModel->rowCount() < 8) {
            autoLoadHomeContinuations(reqId, 2);
        }
    });
}

void AppController::autoLoadHomeContinuations(quint64 reqId, int remainingPages)
{
    if (remainingPages <= 0 || reqId != m_homeReqId || m_homeContinuation.isEmpty()) {
        return;
    }
    const QString cont = m_homeContinuation;
    m_ytm->fetchHome(m_homeParams, cont, [this, reqId, remainingPages](const HomePageData &data, const QString &err) {
        if (reqId != m_homeReqId) {
            return;
        }
        if (!err.isEmpty()) {
            return;
        }
        QList<HomeShelf> shelves = data.shelves;
        applyCachedArtworkOverrides(shelves);
        applyCachedMetadata(shelves);
        m_homeModel->appendShelves(shelves);
        m_homeContinuation = data.continuation;
        emit homeStateChanged();
        enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
        enqueueMissingDurationEnrichment(shelves);
        if (!m_homeContinuation.isEmpty() && m_homeModel->rowCount() < 8) {
            autoLoadHomeContinuations(reqId, remainingPages - 1);
        }
    });
}

void AppController::loadMoreHome()
{
    if (m_homeLoading || m_homeContinuation.isEmpty()) {
        return;
    }
    const quint64 reqId = m_homeReqId;
    m_homeLoading = true;
    emit homeStateChanged();

    m_ytm->fetchHome(m_homeParams, m_homeContinuation, [this, reqId](const HomePageData &data, const QString &err) {
        if (reqId != m_homeReqId) {
            return;
        }
        m_homeLoading = false;
        if (err.isEmpty()) {
            QList<HomeShelf> shelves = data.shelves;
            applyCachedArtworkOverrides(shelves);
            applyCachedMetadata(shelves);
            m_homeModel->appendShelves(shelves);
            m_homeContinuation = data.continuation;
            enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
            enqueueMissingDurationEnrichment(shelves);
        } else {
            m_homeContinuation.clear();
        }
        emit homeStateChanged();
    });
}

void AppController::requestSearchSuggestions(const QString &query)
{
    const quint64 reqId = ++m_suggestReqId;
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) {
        m_searchSuggestions.clear();
        emit searchSuggestionsChanged();
        return;
    }
    m_ytm->fetchSearchSuggestions(trimmed, [this, reqId](const QList<SearchSuggestion> &list, const QString &err) {
        if (reqId != m_suggestReqId || !err.isEmpty()) {
            return;
        }
        m_searchSuggestions.clear();
        for (const auto &s : list) {
            m_searchSuggestions.append(s.toVariantMap());
        }
        emit searchSuggestionsChanged();
    });
}

void AppController::clearSearchSuggestions()
{
    ++m_suggestReqId;
    if (!m_searchSuggestions.isEmpty()) {
        m_searchSuggestions.clear();
        emit searchSuggestionsChanged();
    }
}

void AppController::applySearchResults(const SearchResultsData &data)
{
    if (!data.filters.isEmpty()) {
        m_searchFilters.clear();
        for (const auto &f : data.filters) {
            QVariantMap m = f.toVariantMap();
            if (!m_lastSearchParams.isEmpty()) {
                m.insert(QStringLiteral("isSelected"), f.params == m_lastSearchParams);
            }
            m_searchFilters.append(std::move(m));
        }
    } else if (!m_lastSearchParams.isEmpty() && !m_searchFilters.isEmpty()) {
        QVariantList updatedFilters;
        updatedFilters.reserve(m_searchFilters.size());
        for (const QVariant &v : std::as_const(m_searchFilters)) {
            QVariantMap m = v.toMap();
            m.insert(QStringLiteral("isSelected"), m.value(QStringLiteral("params")).toString() == m_lastSearchParams);
            updatedFilters.append(std::move(m));
        }
        m_searchFilters = std::move(updatedFilters);
    }

    m_hasSearchTopResult = data.hasTopResult;
    m_searchTopResult = data.topResult.toVariantMap();
    if (data.hasTopResult) {
        m_searchTopResult.insert(QStringLiteral("imageSource"), highResArtworkUrlFor(data.topResult.thumbnailUrl));
    }

    QList<TrackItem> tracks = data.tracks;
    QList<TrackItem> videoTracks = data.videoTracks;
    QList<HomeShelf> shelves = data.shelves;
    applyCachedArtworkOverrides(tracks);
    applyCachedArtworkOverrides(videoTracks);
    applyCachedArtworkOverrides(shelves);
    applyCachedMetadata(tracks);
    applyCachedMetadata(videoTracks);
    applyCachedMetadata(shelves);

    m_searchTracksModel->setTracks(tracks);
    m_searchVideosModel->setTracks(videoTracks);
    m_searchShelvesModel->setShelves(shelves);
    m_searchContinuation = data.continuation;
    enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
    enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
    enqueueMissingDurationEnrichment(tracks);
    enqueueMissingDurationEnrichment(videoTracks);
    enqueueMissingDurationEnrichment(shelves);
}

void AppController::performSearch(const QString &query, const QString &params)
{
    const QString clean = query.trimmed();
    if (clean.isEmpty()) {
        return;
    }
    const bool sameQuery = (clean == m_lastSearchQuery);
    if (!sameQuery && m_db && !(m_auth && m_auth->isAnonymousMode())) {
        m_db->addSearchQuery(clean);
        emit searchHistoryChanged();
    }

    const quint64 reqId = ++m_searchReqId;
    m_lastSearchQuery = clean;
    m_lastSearchParams = params;
    m_searchContinuation.clear();
    m_searchError.clear();
    clearSearchSuggestions();

    const QString cacheKey = clean.toLower() + QChar(0x1f) + params;
    if (m_searchCache.contains(cacheKey)) {
        m_searchLoading = false;
        applySearchResults(m_searchCache.value(cacheKey));
        emit searchStateChanged();
        return;
    }

    // Optimistically highlight selected filter chip & clear stale items immediately so skeletons render right away
    if (sameQuery && !m_searchFilters.isEmpty()) {
        QVariantList updatedFilters;
        updatedFilters.reserve(m_searchFilters.size());
        for (const QVariant &v : std::as_const(m_searchFilters)) {
            QVariantMap m = v.toMap();
            m.insert(QStringLiteral("isSelected"), m.value(QStringLiteral("params")).toString() == params);
            updatedFilters.append(std::move(m));
        }
        m_searchFilters = std::move(updatedFilters);
    } else if (!sameQuery) {
        m_searchFilters.clear();
    }
    m_hasSearchTopResult = false;
    m_searchTopResult.clear();
    m_searchTracksModel->clear();
    m_searchVideosModel->clear();
    m_searchShelvesModel->clear();
    m_searchLoading = true;
    emit searchStateChanged();

    m_ytm->search(clean, params, QString(), [this, reqId, cacheKey](const SearchResultsData &data, const QString &err) {
        if (reqId != m_searchReqId) {
            return;
        }
        m_searchLoading = false;
        if (!err.isEmpty()) {
            m_searchError = err;
            emit searchStateChanged();
            return;
        }
        if (!m_searchCache.contains(cacheKey)) {
            if (m_searchCacheOrder.size() >= 40) {
                const QString oldest = m_searchCacheOrder.takeFirst();
                m_searchCache.remove(oldest);
            }
            m_searchCacheOrder.append(cacheKey);
        }
        m_searchCache.insert(cacheKey, data);
        applySearchResults(data);
        emit searchStateChanged();
    });
}

void AppController::loadMoreSearch()
{
    if (m_searchLoading || m_searchContinuation.isEmpty()) {
        return;
    }
    const quint64 reqId = m_searchReqId;
    m_searchLoading = true;
    emit searchStateChanged();

    m_ytm->search(m_lastSearchQuery, m_lastSearchParams, m_searchContinuation,
                  [this, reqId](const SearchResultsData &data, const QString &err) {
                      if (reqId != m_searchReqId) {
                          return;
                      }
                      m_searchLoading = false;
                      if (err.isEmpty()) {
                          QList<TrackItem> tracks = data.tracks;
                          QList<TrackItem> videoTracks = data.videoTracks;
                          QList<HomeShelf> shelves = data.shelves;
                          applyCachedArtworkOverrides(tracks);
                          applyCachedArtworkOverrides(videoTracks);
                          applyCachedArtworkOverrides(shelves);
                          applyCachedMetadata(tracks);
                          applyCachedMetadata(videoTracks);
                          applyCachedMetadata(shelves);

                          auto filterNewTracks = [](TrackListModel *model, const QList<TrackItem> &incoming) {
                              QSet<QString> seen;
                              for (const auto &existing : model->tracks()) {
                                  if (!existing.videoId.isEmpty()) {
                                      seen.insert(existing.videoId);
                                  }
                              }
                              QList<TrackItem> unique;
                              for (const auto &t : incoming) {
                                  if (!t.videoId.isEmpty() && seen.contains(t.videoId)) {
                                      continue;
                                  }
                                  if (!t.videoId.isEmpty()) {
                                      seen.insert(t.videoId);
                                  }
                                  unique.append(t);
                              }
                              return unique;
                          };

                          const QList<TrackItem> newTracks = filterNewTracks(m_searchTracksModel, tracks);
                          const QList<TrackItem> newVideos = filterNewTracks(m_searchVideosModel, videoTracks);
                          m_searchTracksModel->appendTracks(newTracks);
                          m_searchVideosModel->appendTracks(newVideos);

                          if (m_searchShelvesModel->rowCount() == 1 && shelves.size() == 1) {
                              m_searchShelvesModel->appendItemsToShelf(0, shelves.first().items);
                          } else {
                              m_searchShelvesModel->appendShelves(shelves);
                          }
                          m_searchContinuation = data.continuation;
                          enqueueVideoArtworkEnrichment(newTracks, m_artworkEnrichGen);
                          enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
                          enqueueMissingDurationEnrichment(newTracks);
                          enqueueMissingDurationEnrichment(newVideos);
                          enqueueMissingDurationEnrichment(shelves);
                      } else {
                          m_searchContinuation.clear();
                      }
                      emit searchStateChanged();
                  });
}

void AppController::clearSearchResults()
{
    ++m_searchReqId;
    m_searchLoading = false;
    m_lastSearchQuery.clear();
    m_lastSearchParams.clear();
    m_searchContinuation.clear();
    m_searchError.clear();
    m_searchFilters.clear();
    m_hasSearchTopResult = false;
    m_searchTopResult.clear();
    m_searchTracksModel->clear();
    m_searchVideosModel->clear();
    m_searchShelvesModel->clear();
    clearSearchSuggestions();
    emit searchStateChanged();
}

void AppController::removeSearchHistoryItem(const QString &query)
{
    if (m_db) {
        m_db->removeSearchQuery(query);
        emit searchHistoryChanged();
    }
}

void AppController::clearSearchHistory()
{
    if (m_db) {
        m_db->clearSearchHistory();
        emit searchHistoryChanged();
    }
}

QString AppController::songsSearchParams() const
{
    return InnertubeClient::songsSearchParams();
}

void AppController::loadLibraryTab(int tabIndex)
{
    m_libraryEverLoaded = true;
    m_activeLibraryTab = tabIndex;
    m_libraryError.clear();
    m_libraryContinuation.clear();
    m_libraryBrowseId.clear();
    m_libraryPlaylistId.clear();
    m_libraryTracksModel->resetFilterAndSort();
    m_libraryTracksModel->clear();
    m_libraryShelvesModel->clear();

    if (tabIndex == 6) {
        m_libraryLoading = false;
        if (m_downloads) {
            m_libraryTracksModel->setTracks(m_downloads->completedTracks());
        }
        emit libraryStateChanged();
        return;
    }

    if (tabIndex == 4 && m_auth && m_auth->isAnonymousMode()) {
        // Never surface persisted local history while browsing anonymously
        emit libraryStateChanged();
        return;
    }

    if (tabIndex == 2) {
        rebuildLibraryAlbums();
        if (!m_auth || !m_auth->isSignedIn()) {
            emit libraryStateChanged();
            return;
        }
    }

    if (tabIndex == 3) {
        m_subscribedArtists.clear();
        m_corpusTrackArtists.clear();
        m_artistsSubContinuation.clear();
        m_artistsTrackContinuation.clear();
        m_libraryArtists.clear();
        emit libraryArtistsChanged();
        if (!m_auth || !m_auth->isSignedIn()) {
            emit libraryStateChanged();
            return;
        }
        m_libraryBrowseId = QStringLiteral("FEmusic_library_corpus_artists");
        const quint64 libReqId = ++m_libraryReqId;
        m_artistsPendingFetches = 2;
        m_libraryLoading = true;
        emit libraryStateChanged();

        auto handleArtistsResp = [this, libReqId](bool isSubscribedSource, const BrowseDetailData &data, const QString &err) {
            if (m_activeLibraryTab != 3 || libReqId != m_libraryReqId) {
                return;
            }
            if (err.isEmpty()) {
                QList<ShelfItem> &dest = isSubscribedSource ? m_subscribedArtists : m_corpusTrackArtists;
                for (const HomeShelf &shelf : data.shelves) {
                    for (const ShelfItem &it : shelf.items) {
                        if (!it.browseId.isEmpty()) {
                            dest.append(it);
                            if (isSubscribedSource) {
                                m_followedArtistIds.insert(it.browseId);
                            }
                        }
                    }
                }
                if (isSubscribedSource) {
                    m_artistsSubContinuation = data.continuation;
                } else {
                    m_artistsTrackContinuation = data.continuation;
                }
            } else if (m_libraryError.isEmpty() && isSubscribedSource) {
                m_libraryError = err;
            }
            m_artistsPendingFetches = qMax(0, m_artistsPendingFetches - 1);
            m_libraryContinuation = !m_artistsSubContinuation.isEmpty()
                                        ? m_artistsSubContinuation
                                        : m_artistsTrackContinuation;
            rebuildLibraryArtists();
            if (m_artistsPendingFetches == 0) {
                m_libraryLoading = false;
                if (!m_libraryArtists.isEmpty()) {
                    m_libraryError.clear();
                }
                emit libraryStateChanged();
            }
        };

        m_ytm->fetchBrowse(QStringLiteral("FEmusic_library_corpus_artists"), QString(), QString(),
                           [handleArtistsResp](const BrowseDetailData &data, const QString &err) {
                               handleArtistsResp(true, data, err);
                           });
        m_ytm->fetchBrowse(QStringLiteral("FEmusic_library_corpus_track_artists"), QString(), QString(),
                           [handleArtistsResp](const BrowseDetailData &data, const QString &err) {
                               handleArtistsResp(false, data, err);
                           });
        return;
    }

    if (tabIndex == 4 && (!m_auth || !m_auth->isSignedIn())) {
        // Local offline history fallback when signed out
        if (m_db) {
            QList<TrackItem> hist = m_db->localHistory(100);
            applyCachedArtworkOverrides(hist);
            m_libraryTracksModel->setTracks(hist);
            resetArtworkEnrichmentQueue();
            enqueueVideoArtworkEnrichment(hist, m_artworkEnrichGen);
        }
        emit libraryStateChanged();
        return;
    }

    if (!m_auth || !m_auth->isSignedIn()) {
        emit libraryStateChanged();
        return;
    }

    QString browseId = QStringLiteral("VLLM");
    switch (tabIndex) {
    case 0:
        browseId = QStringLiteral("VLLM");
        break;
    case 1:
        browseId = QStringLiteral("FEmusic_liked_playlists");
        break;
    case 2:
        browseId = QStringLiteral("FEmusic_liked_albums");
        break;
    case 3:
        browseId = QStringLiteral("FEmusic_library_corpus_artists");
        break;
    case 4:
        browseId = QStringLiteral("FEmusic_history");
        break;
    case 5:
        browseId = QStringLiteral("FEmusic_library_privately_owned_tracks");
        break;
    default:
        break;
    }

    m_libraryBrowseId = browseId;
    m_libraryPlaylistId = (tabIndex == 0) ? QStringLiteral("LM") : QString();
    const quint64 libReqId = ++m_libraryReqId;
    m_libraryLoading = true;
    emit libraryStateChanged();

    m_ytm->fetchBrowse(browseId, QString(), QString(), [this, tabIndex, libReqId](const BrowseDetailData &data, const QString &err) {
        if (m_activeLibraryTab != tabIndex || libReqId != m_libraryReqId) {
            return;
        }
        m_libraryLoading = false;
        if (!err.isEmpty()) {
            m_libraryError = err;
            emit libraryStateChanged();
            return;
        }
        if (m_libraryPlaylistId.isEmpty() && !data.playlistId.isEmpty()) {
            m_libraryPlaylistId = data.playlistId;
        }
        m_libraryContinuation = data.continuation;
        QList<TrackItem> tracks = data.tracks;
        QList<HomeShelf> shelves = data.shelves;
        applyCachedArtworkOverrides(tracks);
        applyCachedArtworkOverrides(shelves);
        applyCachedMetadata(tracks);
        applyCachedMetadata(shelves);
        if (tabIndex == 0) {
            m_cachedLikedTracks = tracks;
            m_likedSongsCached = true;
            m_likedContinuation = data.continuation;
            registerKnownSavedTracks(tracks);
            emit triageStateChanged();
        } else if (tabIndex == 2) {
            ingestRemoteAlbumsFromShelves(shelves, true);
        } else if (tabIndex == 4) {
            registerKnownSavedTracks(tracks);
        }
        m_libraryTracksModel->setTracks(tracks);
        m_libraryShelvesModel->setShelves(shelves);
        emit libraryStateChanged();
        resetArtworkEnrichmentQueue();
        enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
        enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
        enqueueMissingDurationEnrichment(tracks);
        enqueueMissingDurationEnrichment(shelves);
    });
}

void AppController::loadMoreLibrary()
{
    if (m_libraryLoading || m_libraryContinuation.isEmpty() || m_libraryBrowseId.isEmpty()) {
        return;
    }
    const int tabIndex = m_activeLibraryTab;
    const quint64 libReqId = m_libraryReqId;
    m_libraryLoading = true;
    emit libraryStateChanged();

    if (tabIndex == 3) {
        int pending = 0;
        const QString subCont = m_artistsSubContinuation;
        const QString trackCont = m_artistsTrackContinuation;
        if (!subCont.isEmpty()) {
            ++pending;
        }
        if (!trackCont.isEmpty()) {
            ++pending;
        }
        if (pending == 0) {
            m_libraryLoading = false;
            m_libraryContinuation.clear();
            emit libraryStateChanged();
            return;
        }
        m_artistsPendingFetches = pending;

        auto handleMore = [this, libReqId](bool isSubscribedSource, const BrowseDetailData &data, const QString &err) {
            if (m_activeLibraryTab != 3 || libReqId != m_libraryReqId) {
                return;
            }
            if (err.isEmpty()) {
                QList<ShelfItem> &dest = isSubscribedSource ? m_subscribedArtists : m_corpusTrackArtists;
                for (const HomeShelf &shelf : data.shelves) {
                    for (const ShelfItem &it : shelf.items) {
                        if (!it.browseId.isEmpty()) {
                            dest.append(it);
                            if (isSubscribedSource) {
                                m_followedArtistIds.insert(it.browseId);
                            }
                        }
                    }
                }
                if (isSubscribedSource) {
                    m_artistsSubContinuation = data.continuation;
                } else {
                    m_artistsTrackContinuation = data.continuation;
                }
            } else {
                if (isSubscribedSource) {
                    m_artistsSubContinuation.clear();
                } else {
                    m_artistsTrackContinuation.clear();
                }
            }
            m_artistsPendingFetches = qMax(0, m_artistsPendingFetches - 1);
            m_libraryContinuation = !m_artistsSubContinuation.isEmpty()
                                        ? m_artistsSubContinuation
                                        : m_artistsTrackContinuation;
            rebuildLibraryArtists();
            if (m_artistsPendingFetches == 0) {
                m_libraryLoading = false;
                emit libraryStateChanged();
            }
        };

        if (!subCont.isEmpty()) {
            m_ytm->fetchBrowse(QStringLiteral("FEmusic_library_corpus_artists"), QString(), subCont,
                               [handleMore](const BrowseDetailData &data, const QString &err) {
                                   handleMore(true, data, err);
                               });
        }
        if (!trackCont.isEmpty()) {
            m_ytm->fetchBrowse(QStringLiteral("FEmusic_library_corpus_track_artists"), QString(), trackCont,
                               [handleMore](const BrowseDetailData &data, const QString &err) {
                                   handleMore(false, data, err);
                               });
        }
        return;
    }

    m_ytm->fetchBrowse(m_libraryBrowseId, QString(), m_libraryContinuation,
                       [this, tabIndex, libReqId](const BrowseDetailData &data, const QString &err) {
                           if (m_activeLibraryTab != tabIndex || libReqId != m_libraryReqId) {
                               return;
                           }
                           m_libraryLoading = false;
                           if (err.isEmpty()) {
                               QList<TrackItem> tracks = data.tracks;
                               QList<HomeShelf> shelves = data.shelves;
                               applyCachedArtworkOverrides(tracks);
                               applyCachedArtworkOverrides(shelves);
                               applyCachedMetadata(tracks);
                               applyCachedMetadata(shelves);
                               if (tabIndex == 0) {
                                   m_cachedLikedTracks.append(tracks);
                                   m_likedContinuation = data.continuation;
                                   registerKnownSavedTracks(tracks);
                                   emit triageStateChanged();
                               } else if (tabIndex == 2) {
                                   ingestRemoteAlbumsFromShelves(shelves, false);
                               } else if (tabIndex == 4) {
                                   registerKnownSavedTracks(tracks);
                               }
                               m_libraryTracksModel->appendTracks(tracks);
                               m_libraryShelvesModel->appendShelves(shelves);
                               m_libraryContinuation = data.continuation;
                               enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
                               enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
                               enqueueMissingDurationEnrichment(tracks);
                               enqueueMissingDurationEnrichment(shelves);
                           } else {
                               m_libraryContinuation.clear();
                           }
                           emit libraryStateChanged();
                       });
}

void AppController::refreshUserPlaylists()
{
    if (!m_auth || !m_auth->isSignedIn()) {
        m_userPlaylists.clear();
        emit userPlaylistsChanged();
        return;
    }
    m_ytm->fetchBrowse(QStringLiteral("FEmusic_liked_playlists"), QString(), QString(),
                       [this](const BrowseDetailData &data, const QString &err) {
                           if (!err.isEmpty()) {
                               return;
                           }
                           QVariantList list;
                           for (const auto &shelf : data.shelves) {
                               for (const auto &item : shelf.items) {
                                   if (item.kind == ShelfItem::Kind::Playlist || item.browseId.startsWith(QStringLiteral("VL"))) {
                                       QString plId = item.playlistId;
                                       if (plId.isEmpty() && item.browseId.startsWith(QStringLiteral("VL"))) {
                                           plId = item.browseId.mid(2);
                                       }
                                       if (item.browseId == QStringLiteral("VLLM")
                                           || plId == QStringLiteral("LM")
                                           || item.browseId == QStringLiteral("FEmusic_liked_videos")) {
                                           continue;
                                       }
                                       QVariantMap m = item.toVariantMap();
                                       m.insert(QStringLiteral("imageSource"), artworkUrlFor(item.thumbnailUrl));
                                       m.insert(QStringLiteral("rawPlaylistId"), plId);
                                       list.append(m);
                                   }
                               }
                           }
                           m_userPlaylists = list;
                           emit userPlaylistsChanged();
                           if (m_pickerTargetTrack.isValid()) {
                               preparePlaylistPickerForTrack(m_pickerTargetTrack.toVariantMap());
                           }
                       });
}

void AppController::openDetail(const QString &browseId, const QString &params)
{
    if (browseId.isEmpty()) {
        return;
    }
    emit navigateToDetailRequested(QStringLiteral("Loading..."));
    openDetailInternal(browseId, params, true);
}

void AppController::openDetailInternal(const QString &browseId, const QString &params, bool allowExplicitRedirect)
{
    if (browseId.isEmpty()) {
        return;
    }
    const quint64 detailReqId = ++m_detailReqId;
    m_detailError.clear();
    m_detailContinuation.clear();
    m_detailTracksModel->resetFilterAndSort();
    m_detailTracksModel->clear();
    m_detailShelvesModel->clear();
    m_detailLoading = true;
    emit detailStateChanged();

    m_ytm->fetchBrowse(browseId, params, QString(), [this, detailReqId, allowExplicitRedirect](const BrowseDetailData &data, const QString &err) {
        if (detailReqId != m_detailReqId) {
            return;
        }
        if (!err.isEmpty()) {
            m_detailLoading = false;
            m_detailError = err;
            emit detailStateChanged();
            return;
        }

        const bool anyTrackExplicit = std::any_of(data.tracks.cbegin(), data.tracks.cend(),
                                                  [](const TrackItem &t) { return t.isExplicit; });
        const bool resolvedExplicit = data.isExplicit || anyTrackExplicit;

        if (allowExplicitRedirect && data.isAlbum && !resolvedExplicit) {
            const QString targetTitle = InnertubeParser::normalizeEditionTitle(data.title);
            for (const auto &shelf : data.shelves) {
                if (!shelf.title.contains(QStringLiteral("other version"), Qt::CaseInsensitive)) {
                    continue;
                }
                for (const auto &item : shelf.items) {
                    if (item.isExplicit && !item.browseId.isEmpty() && item.browseId != data.browseId
                        && !targetTitle.isEmpty()
                        && InnertubeParser::normalizeEditionTitle(item.title) == targetTitle) {
                        openDetailInternal(item.browseId, item.params, false);
                        return;
                    }
                }
            }
        }

        const QString heroArtworkUrl = ArtworkCache::upgradeArtworkUrl(data.thumbnailUrl, 544);

        bool inUserLibrary = data.isEditable;
        if (!inUserLibrary && (data.isPlaylist || data.browseId.startsWith(QStringLiteral("VL")))) {
            for (const QVariant &v : std::as_const(m_userPlaylists)) {
                const QVariantMap pm = v.toMap();
                const QString pBrowseId = pm.value(QStringLiteral("browseId")).toString();
                const QString pRawId = pm.value(QStringLiteral("rawPlaylistId")).toString();
                if ((!data.browseId.isEmpty() && pBrowseId == data.browseId)
                    || (!data.playlistId.isEmpty() && pRawId == data.playlistId)) {
                    inUserLibrary = true;
                    break;
                }
            }
        }

        m_detailLoading = false;
        m_currentDetail = data;
        m_detailContinuation = data.continuation;
        m_detailHeader = QVariantMap{
            {QStringLiteral("browseId"), data.browseId},
            {QStringLiteral("title"), data.title},
            {QStringLiteral("subtitle"), data.subtitle},
            {QStringLiteral("secondSubtitle"), data.secondSubtitle},
            {QStringLiteral("description"), data.description},
            {QStringLiteral("thumbnailUrl"), data.thumbnailUrl},
            {QStringLiteral("imageSource"), artworkUrlFor(heroArtworkUrl)},
            {QStringLiteral("playlistId"), data.playlistId},
            {QStringLiteral("radioPlaylistId"), data.radioPlaylistId},
            {QStringLiteral("isArtist"), data.isArtist},
            {QStringLiteral("isAlbum"), data.isAlbum},
            {QStringLiteral("isPlaylist"), data.isPlaylist},
            {QStringLiteral("isExplicit"), resolvedExplicit},
            {QStringLiteral("isEditable"), data.isEditable},
            {QStringLiteral("isInLibrary"), inUserLibrary},
            {QStringLiteral("isPinned"), isPlaylistPinned(data.browseId)},
            {QStringLiteral("isSaved"), isAlbumSaved(data.browseId)},
            {QStringLiteral("isSubscribed"), data.isSubscribed},
            {QStringLiteral("subscribeChannelId"), data.subscribeChannelId},
        };
        QList<TrackItem> tracks = data.tracks;
        QList<HomeShelf> shelves = data.shelves;
        applyCachedArtworkOverrides(tracks);
        applyCachedArtworkOverrides(shelves);
        applyCachedMetadata(tracks);
        applyCachedMetadata(shelves);
        if (inUserLibrary || isPlaylistPinned(data.browseId)) {
            registerKnownSavedTracks(tracks);
        }
        if ((data.isPlaylist || data.browseId.startsWith(QStringLiteral("VL"))) && !data.playlistId.isEmpty()) {
            m_playlistTracksCache.insert(data.playlistId, tracks);
        }
        m_detailTracksModel->setTracks(tracks);
        m_detailShelvesModel->setShelves(shelves);
        emit detailStateChanged();
        emit navigateToDetailRequested(data.title);
        resetArtworkEnrichmentQueue();
        enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
        enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
        enqueueMissingDurationEnrichment(tracks);
        enqueueMissingDurationEnrichment(shelves);

        if (m_artwork && !heroArtworkUrl.isEmpty()) {
            const QPointer<AppController> self(this);
            m_artwork->fetchArtwork(heroArtworkUrl,
                                    [self, detailReqId](const QImage &, const QString &, const QColor &dominant) {
                                        if (!self || detailReqId != self->m_detailReqId || !dominant.isValid()) {
                                            return;
                                        }
                                        self->m_detailHeader.insert(QStringLiteral("dominantColor"), dominant);
                                        emit self->detailStateChanged();
                                    });
        }
    });
}

void AppController::loadMoreDetail()
{
    if (m_detailLoading || m_detailContinuation.isEmpty()) {
        return;
    }
    const quint64 detailReqId = m_detailReqId;
    m_detailLoading = true;
    emit detailStateChanged();

    m_ytm->fetchBrowse(m_currentDetail.browseId, QString(), m_detailContinuation,
                       [this, detailReqId](const BrowseDetailData &data, const QString &err) {
                           if (detailReqId != m_detailReqId) {
                               return;
                           }
                           m_detailLoading = false;
                           if (err.isEmpty()) {
                               QList<TrackItem> tracks = data.tracks;
                               QList<HomeShelf> shelves = data.shelves;
                               applyCachedArtworkOverrides(tracks);
                               applyCachedArtworkOverrides(shelves);
                               applyCachedMetadata(tracks);
                               applyCachedMetadata(shelves);
                               m_detailTracksModel->appendTracks(tracks);
                               if ((m_currentDetail.isPlaylist || m_currentDetail.browseId.startsWith(QStringLiteral("VL")))
                                   && !m_currentDetail.playlistId.isEmpty() && !tracks.isEmpty()) {
                                   m_playlistTracksCache[m_currentDetail.playlistId].append(tracks);
                               }
                               m_detailShelvesModel->appendShelves(shelves);
                               m_detailContinuation = data.continuation;
                               enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
                               enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
                               enqueueMissingDurationEnrichment(tracks);
                               enqueueMissingDurationEnrichment(shelves);
                           } else {
                               m_detailContinuation.clear();
                           }
                           emit detailStateChanged();
                       });
}

void AppController::toggleDetailSubscribe()
{
    if (m_currentDetail.subscribeChannelId.isEmpty()) {
        return;
    }
    const bool nextSub = !m_currentDetail.isSubscribed;
    m_ytm->setArtistSubscribed(m_currentDetail.subscribeChannelId, nextSub,
                               [this, nextSub](bool ok, const QString &, const QString &err) {
                                   if (ok) {
                                       m_currentDetail.isSubscribed = nextSub;
                                       m_detailHeader.insert(QStringLiteral("isSubscribed"), nextSub);
                                       const QString chanId = m_currentDetail.subscribeChannelId;
                                       if (!chanId.isEmpty()) {
                                           if (nextSub) {
                                               m_followedArtistIds.insert(chanId);
                                           } else {
                                               m_followedArtistIds.remove(chanId);
                                           }
                                           rebuildLibraryArtists();
                                       }
                                       emit detailStateChanged();
                                       emit statusToastRequested(nextSub ? QStringLiteral("Subscribed to artist")
                                                                         : QStringLiteral("Unsubscribed"));
                                   } else if (!err.isEmpty()) {
                                       emit statusToastRequested(err);
                                   }
                               });
}

void AppController::ensureRelatedLoaded()
{
    if (m_playback) {
        m_playback->ensureCurrentTrackMetadataLoaded();
    }
    if (m_relatedLoadedForCurrent || m_relatedLoading || m_pendingRelatedBrowseId.isEmpty()) {
        return;
    }
    m_relatedLoadedForCurrent = true;
    loadRelated(m_pendingRelatedBrowseId);
}

void AppController::loadRelated(const QString &browseId)
{
    if (browseId.isEmpty()) {
        return;
    }
    m_relatedLoading = true;
    emit relatedStateChanged();

    const QString expectedId = browseId;
    m_ytm->fetchBrowse(browseId, QString(), QString(), [this, expectedId](const BrowseDetailData &data, const QString &err) {
        m_relatedLoading = false;
        if (m_pendingRelatedBrowseId == expectedId && err.isEmpty()) {
            m_relatedModel->setShelves(data.shelves);
        }
        emit relatedStateChanged();
    });
}

TrackItem AppController::trackFromMap(const QVariantMap &map)
{
    TrackItem t;
    t.videoId = map.value(QStringLiteral("videoId")).toString();
    t.title = map.value(QStringLiteral("title")).toString();
    t.durationSeconds = map.value(QStringLiteral("durationSeconds")).toInt();
    t.durationText = map.value(QStringLiteral("durationText")).toString();
    t.thumbnailUrl = map.value(QStringLiteral("thumbnailUrl")).toString();
    t.isExplicit = map.value(QStringLiteral("isExplicit")).toBool();
    t.isVideo = map.value(QStringLiteral("isVideo")).toBool();
    t.likeStatus = map.value(QStringLiteral("likeStatus")).toString();
    if (t.likeStatus.isEmpty()) {
        t.likeStatus = QStringLiteral("INDIFFERENT");
    }
    t.setVideoId = map.value(QStringLiteral("setVideoId")).toString();
    t.playlistId = map.value(QStringLiteral("playlistId")).toString();
    t.album.title = map.value(QStringLiteral("albumTitle")).toString();
    t.album.browseId = map.value(QStringLiteral("albumBrowseId")).toString();

    const QVariantList artistList = map.value(QStringLiteral("artists")).toList();
    for (const auto &v : artistList) {
        const QVariantMap am = v.toMap();
        t.artists.append(ArtistRef{
            am.value(QStringLiteral("name")).toString(),
            am.value(QStringLiteral("browseId")).toString(),
        });
    }
    if (t.artists.isEmpty()) {
        const QString display = map.value(QStringLiteral("artistDisplay")).toString();
        const QString sub = map.value(QStringLiteral("subtitle")).toString();
        const QString fallback = !display.isEmpty() ? display : sub;
        if (!fallback.isEmpty()) {
            t.artists.append(ArtistRef{fallback, map.value(QStringLiteral("primaryArtistBrowseId")).toString()});
        }
    }
    return t;
}

void AppController::playTrackFromMap(const QVariantMap &trackMap)
{
    m_playback->playTrack(trackFromMap(trackMap));
}

void AppController::playTrackModelAt(TrackListModel *model, int index, const QString &playlistId)
{
    if (!model || index < 0 || index >= model->tracks().size()) {
        return;
    }
    m_playback->playTrackList(model->tracks(), index, playlistId);
}

void AppController::playNextFromMap(const QVariantMap &trackMap)
{
    const TrackItem t = trackFromMap(trackMap);
    if (t.isValid()) {
        m_queue->playNext(t);
        emit statusToastRequested(QStringLiteral("Added \"%1\" to play next").arg(t.title));
    }
}

void AppController::enqueueFromMap(const QVariantMap &trackMap)
{
    const TrackItem t = trackFromMap(trackMap);
    if (t.isValid()) {
        m_queue->enqueue(t);
        emit statusToastRequested(QStringLiteral("Added \"%1\" to queue").arg(t.title));
    }
}

void AppController::playShelfItem(const QVariantMap &itemMap)
{
    const QString kind = itemMap.value(QStringLiteral("kind")).toString();
    const QString videoId = itemMap.value(QStringLiteral("videoId")).toString();
    const QString browseId = itemMap.value(QStringLiteral("browseId")).toString();
    const QString params = itemMap.value(QStringLiteral("params")).toString();

    if (!browseId.isEmpty() && kind != QStringLiteral("track")) {
        openDetail(browseId, params);
        return;
    }
    if (kind == QStringLiteral("track") || (!videoId.isEmpty() && browseId.isEmpty())) {
        playTrackFromMap(itemMap);
        return;
    }
    if (!browseId.isEmpty()) {
        openDetail(browseId, params);
    }
}

void AppController::fetchRemainingForShuffle(const QString &browseId,
                                             const QString &continuation,
                                             bool isLibrary,
                                             const QString &expectedPlaylistId,
                                             quint64 gen,
                                             int remainingPages)
{
    if (continuation.isEmpty() || remainingPages <= 0 || gen != m_shuffleFetchGen || !m_ytm) {
        return;
    }
    m_ytm->fetchBrowse(browseId, QString(), continuation,
                       [this, browseId, isLibrary, expectedPlaylistId, gen, remainingPages](const BrowseDetailData &data, const QString &err) {
                           if (!err.isEmpty() || gen != m_shuffleFetchGen) {
                               return;
                           }
                           if (!m_queue || !m_queue->isShuffle()
                               || m_queue->activePlaylistId() != expectedPlaylistId) {
                               return;
                           }
                           if (!data.tracks.isEmpty()) {
                               if (isLibrary && m_libraryBrowseId == browseId) {
                                   m_libraryTracksModel->appendTracks(data.tracks);
                               } else if (!isLibrary && m_currentDetail.browseId == browseId) {
                                   m_detailTracksModel->appendTracks(data.tracks);
                               }
                               m_queue->appendTracksShuffled(data.tracks);
                           }
                           if (isLibrary && m_libraryBrowseId == browseId) {
                               m_libraryContinuation = data.continuation;
                               emit libraryStateChanged();
                           } else if (!isLibrary && m_currentDetail.browseId == browseId) {
                               m_detailContinuation = data.continuation;
                               emit detailStateChanged();
                           }
                           if (!data.continuation.isEmpty() && remainingPages > 1) {
                               fetchRemainingForShuffle(browseId,
                                                        data.continuation,
                                                        isLibrary,
                                                        expectedPlaylistId,
                                                        gen,
                                                        remainingPages - 1);
                           }
                       });
}

void AppController::playLibraryAll(bool shuffled)
{
    const auto &tracks = m_libraryTracksModel->tracks();
    if (tracks.isEmpty()) {
        return;
    }
    const quint64 gen = ++m_shuffleFetchGen;
    const QString plId = m_libraryPlaylistId.isEmpty() ? m_libraryBrowseId : m_libraryPlaylistId;
    if (shuffled) {
        m_playback->playTrackListShuffled(tracks, plId);
        if (!m_libraryContinuation.isEmpty() && !m_libraryBrowseId.isEmpty()) {
            fetchRemainingForShuffle(m_libraryBrowseId, m_libraryContinuation, true, plId, gen, 8);
        }
    } else {
        m_queue->setShuffle(false);
        m_playback->playTrackList(tracks, 0, plId);
    }
}

void AppController::playDetailAll(bool shuffled)
{
    const auto &tracks = m_detailTracksModel->tracks();
    if (tracks.isEmpty()) {
        if (!m_currentDetail.playlistId.isEmpty()) {
            m_playback->startRadio(QString(), m_currentDetail.playlistId);
        }
        return;
    }
    const quint64 gen = ++m_shuffleFetchGen;
    if (shuffled) {
        m_playback->playTrackListShuffled(tracks, m_currentDetail.playlistId);
        if (!m_detailContinuation.isEmpty() && !m_currentDetail.browseId.isEmpty()) {
            fetchRemainingForShuffle(m_currentDetail.browseId,
                                     m_detailContinuation,
                                     false,
                                     m_currentDetail.playlistId,
                                     gen,
                                     8);
        }
    } else {
        m_queue->setShuffle(false);
        m_playback->playTrackList(tracks, 0, m_currentDetail.playlistId);
    }
}

void AppController::startDetailRadio()
{
    if (!m_currentDetail.radioPlaylistId.isEmpty()) {
        m_playback->startRadio(QString(), m_currentDetail.radioPlaylistId);
    } else if (!m_detailTracksModel->tracks().isEmpty()) {
        m_playback->startRadio(m_detailTracksModel->tracks().first().videoId, m_currentDetail.playlistId);
    }
}

void AppController::searchTrackVersions(const QVariantMap &trackMap)
{
    m_versionSourceTrack = trackMap;
    const TrackItem src = trackFromMap(trackMap);
    const QString normalized = LyricsParser::normalizeTrackTitle(src.title);
    const QString cleanTitle = normalized.isEmpty() ? src.title.trimmed() : normalized;
    const QString artist = src.artists.isEmpty() ? QString() : src.artists.first().name.trimmed();
    const QString query = QString(cleanTitle + QLatin1Char(' ') + artist).trimmed();

    const quint64 reqId = ++m_versionReqId;
    m_trackVersions.clear();
    m_trackVersionsError.clear();

    if (query.isEmpty()) {
        m_trackVersionsLoading = false;
        m_trackVersionsError = QStringLiteral("Track title unavailable");
        emit trackVersionsChanged();
        return;
    }

    m_trackVersionsLoading = true;
    emit trackVersionsChanged();

    struct GatherState {
        int pending = 2;
        QList<TrackItem> tracks;
        QSet<QString> seenIds;
        QString firstError;
    };
    auto state = std::make_shared<GatherState>();

    auto handleBatch = [this, reqId, src, state](const QList<TrackItem> &items, const QString &err) {
        if (reqId != m_versionReqId) {
            return;
        }
        if (!err.isEmpty() && state->firstError.isEmpty()) {
            state->firstError = err;
        }
        for (const TrackItem &t : items) {
            if (t.isValid() && !state->seenIds.contains(t.videoId)) {
                state->seenIds.insert(t.videoId);
                state->tracks.append(t);
            }
        }
        if (--state->pending > 0) {
            return;
        }

        m_trackVersionsLoading = false;
        if (state->tracks.isEmpty() && !state->firstError.isEmpty()) {
            m_trackVersionsError = state->firstError;
        }

        const QString targetTitle = InnertubeParser::normalizeEditionTitle(src.title);
        const QString targetArtist = src.artists.isEmpty()
                                         ? QString()
                                         : InnertubeParser::normalizeArtistName(src.artists.first().name);

        std::stable_sort(state->tracks.begin(), state->tracks.end(),
                         [&src, &targetTitle, &targetArtist](const TrackItem &a, const TrackItem &b) {
                             const bool aExact = !targetTitle.isEmpty()
                                                 && InnertubeParser::normalizeEditionTitle(a.title) == targetTitle;
                             const bool bExact = !targetTitle.isEmpty()
                                                 && InnertubeParser::normalizeEditionTitle(b.title) == targetTitle;
                             if (aExact != bExact) {
                                 return aExact;
                             }

                             auto matchesArtist = [&targetArtist](const TrackItem &t) {
                                 if (targetArtist.isEmpty()) {
                                     return false;
                                 }
                                 for (const ArtistRef &ar : t.artists) {
                                     if (InnertubeParser::normalizeArtistName(ar.name) == targetArtist) {
                                         return true;
                                     }
                                 }
                                 return false;
                             };
                             const bool aArtist = matchesArtist(a);
                             const bool bArtist = matchesArtist(b);
                             if (aArtist != bArtist) {
                                 return aArtist;
                             }

                             const int aScore = InnertubeParser::explicitAudioScore(a.isExplicit, a.isVideo);
                             const int bScore = InnertubeParser::explicitAudioScore(b.isExplicit, b.isVideo);
                             if (aScore != bScore) {
                                 return aScore > bScore;
                             }

                             if (src.durationSeconds > 0 && a.durationSeconds > 0 && b.durationSeconds > 0) {
                                 const int aDiff = qAbs(a.durationSeconds - src.durationSeconds);
                                 const int bDiff = qAbs(b.durationSeconds - src.durationSeconds);
                                 if (aDiff != bDiff) {
                                     return aDiff < bDiff;
                                 }
                             }
                             return false;
                         });

        QVariantList out;
        out.reserve(state->tracks.size());
        for (const TrackItem &t : state->tracks) {
            QVariantMap m = t.toVariantMap();
            m.insert(QStringLiteral("imageSource"), artworkUrlFor(t.thumbnailUrl));
            m.insert(QStringLiteral("isCurrentSource"), !src.videoId.isEmpty() && t.videoId == src.videoId);
            out.append(std::move(m));
        }
        m_trackVersions = std::move(out);
        emit trackVersionsChanged();
    };

    m_ytm->searchTrackVersions(query, InnertubeClient::songsSearchParams(), handleBatch);
    m_ytm->searchTrackVersions(query, QString(), handleBatch);
}

void AppController::selectTrackVersion(const QVariantMap &sourceTrackMap,
                                         const QVariantMap &chosenVersionMap,
                                         bool rememberOverride)
{
    const TrackItem source = trackFromMap(sourceTrackMap);
    const TrackItem chosen = trackFromMap(chosenVersionMap);
    if (!chosen.isValid() || !m_playback) {
        return;
    }
    m_playback->applyManualVersionSelection(source, chosen, rememberOverride);
    emit statusToastRequested(QStringLiteral("Switched to \"%1\" (%2)")
                                  .arg(chosen.title,
                                       chosen.isVideo ? QStringLiteral("Video") : QStringLiteral("Audio")));
}

void AppController::rateTrack(const QString &videoId, const QString &rating)
{
    m_playback->setTrackRating(videoId, rating);
    m_searchTracksModel->updateLikeStatus(videoId, rating);
    m_searchVideosModel->updateLikeStatus(videoId, rating);
    m_libraryTracksModel->updateLikeStatus(videoId, rating);
    m_detailTracksModel->updateLikeStatus(videoId, rating);
    m_discoverHistoryModel->updateLikeStatus(videoId, rating);
    if (rating == QLatin1String("LIKE") && !videoId.isEmpty()) {
        m_knownSavedVideoIds.insert(videoId);
    }
}

void AppController::copyTrackLink(const QString &videoId)
{
    if (videoId.isEmpty()) {
        return;
    }
    const QString url = QStringLiteral("https://music.youtube.com/watch?v=%1").arg(videoId);
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(url);
        emit statusToastRequested(QStringLiteral("Copied YouTube Music link to clipboard"));
    }
}

void AppController::copyBrowseLink(const QString &browseId, const QString &playlistId)
{
    QString pl = playlistId.trimmed();
    if (pl.isEmpty() && browseId.startsWith(QStringLiteral("VL"))) {
        pl = browseId.mid(2);
    }
    QString url;
    if (!pl.isEmpty()) {
        url = QStringLiteral("https://music.youtube.com/playlist?list=%1").arg(pl);
    } else if (!browseId.trimmed().isEmpty()) {
        url = QStringLiteral("https://music.youtube.com/browse/%1").arg(browseId.trimmed());
    }
    if (!url.isEmpty()) {
        copyText(url, QStringLiteral("YouTube Music link"));
    }
}

void AppController::copyText(const QString &text, const QString &label)
{
    if (text.trimmed().isEmpty()) {
        return;
    }
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        cb->setText(text.trimmed());
        emit statusToastRequested(label.trimmed().isEmpty()
                                      ? QStringLiteral("Copied to clipboard")
                                      : QStringLiteral("Copied %1 to clipboard").arg(label.trimmed()));
    }
}

void AppController::createPlaylist(const QString &title,
                                   const QString &description,
                                   const QString &privacy,
                                   const QString &initialVideoId)
{
    if (title.trimmed().isEmpty()) {
        return;
    }
    const QStringList ids = initialVideoId.isEmpty() ? QStringList{} : QStringList{initialVideoId};
    m_ytm->createPlaylist(title.trimmed(), description, privacy, ids,
                          [this, title](bool ok, const QString &, const QString &err) {
                              if (ok) {
                                  refreshUserPlaylists();
                                  loadLibraryTab(1);
                                  emit statusToastRequested(QStringLiteral("Created playlist \"%1\"").arg(title));
                              } else if (!err.isEmpty()) {
                                  emit statusToastRequested(err);
                              }
                          });
}

void AppController::deletePlaylist(const QString &playlistId)
{
    m_ytm->deletePlaylist(playlistId, [this](bool ok, const QString &, const QString &err) {
        if (ok) {
            refreshUserPlaylists();
            loadLibraryTab(1);
            emit statusToastRequested(QStringLiteral("Playlist deleted"));
        } else if (!err.isEmpty()) {
            emit statusToastRequested(err);
        }
    });
}

void AppController::renamePlaylist(const QString &playlistId, const QString &newTitle)
{
    if (newTitle.trimmed().isEmpty()) {
        return;
    }
    m_ytm->renamePlaylist(playlistId, newTitle.trimmed(), [this, newTitle](bool ok, const QString &, const QString &err) {
        if (ok) {
            m_detailHeader.insert(QStringLiteral("title"), newTitle.trimmed());
            emit detailStateChanged();
            refreshUserPlaylists();
            emit statusToastRequested(QStringLiteral("Renamed playlist"));
        } else if (!err.isEmpty()) {
            emit statusToastRequested(err);
        }
    });
}

void AppController::addTrackToPlaylist(const QString &playlistId, const QString &videoId)
{
    if (playlistId.isEmpty() || videoId.isEmpty()) {
        return;
    }
    TrackItem fallback;
    fallback.videoId = videoId;
    fallback.playlistId = playlistId;
    const TrackItem cachedTrack = (m_pickerTargetTrack.videoId == videoId) ? m_pickerTargetTrack : fallback;
    m_ytm->addPlaylistItems(playlistId, {videoId}, [this, playlistId, cachedTrack](bool ok, const QString &, const QString &err) {
        if (ok) {
            if (m_playlistTracksCache.contains(playlistId)) {
                m_playlistTracksCache[playlistId].append(cachedTrack);
            }
            emit statusToastRequested(QStringLiteral("Added to playlist"));
        } else if (!err.isEmpty()) {
            emit statusToastRequested(err);
        }
    });
}

void AppController::removeTrackFromDetailPlaylist(int index)
{
    if (index < 0 || index >= m_detailTracksModel->tracks().size() || m_currentDetail.playlistId.isEmpty()) {
        return;
    }
    const TrackItem t = m_detailTracksModel->tracks().at(index);
    if (t.setVideoId.isEmpty()) {
        return;
    }
    const QString plId = m_currentDetail.playlistId;
    m_ytm->removePlaylistItem(plId, t.videoId, t.setVideoId,
                              [this, plId, t](bool ok, const QString &, const QString &err) {
                                  if (ok) {
                                      m_detailTracksModel->removeBySetOrVideoId(t.setVideoId, t.videoId);
                                      if (m_playlistTracksCache.contains(plId)) {
                                          m_playlistTracksCache[plId] = m_detailTracksModel->sourceTracks();
                                      }
                                      emit statusToastRequested(QStringLiteral("Removed track from playlist"));
                                  } else if (!err.isEmpty()) {
                                      emit statusToastRequested(err);
                                  }
                              });
}

void AppController::moveTrackInDetailPlaylist(int fromIndex, int toIndex)
{
    if (!m_currentDetail.isEditable || m_currentDetail.playlistId.isEmpty() || !m_ytm) {
        return;
    }
    if (m_detailTracksModel->isFilteredOrSorted()) {
        emit statusToastRequested(QStringLiteral("Clear track filter and sort to reorder playlist"));
        return;
    }
    const int count = m_detailTracksModel->rowCount();
    if (fromIndex < 0 || toIndex < 0 || fromIndex >= count || toIndex >= count || fromIndex == toIndex) {
        return;
    }
    const TrackItem movedTrack = m_detailTracksModel->tracks().at(fromIndex);
    if (movedTrack.setVideoId.isEmpty()) {
        return;
    }
    if (!m_detailTracksModel->moveTrack(fromIndex, toIndex)) {
        return;
    }
    const auto &updated = m_detailTracksModel->tracks();
    const QString successorSetId = (toIndex + 1 < updated.size()) ? updated.at(toIndex + 1).setVideoId : QString();
    const QString plId = m_currentDetail.playlistId;
    if (m_playlistTracksCache.contains(plId)) {
        m_playlistTracksCache[plId] = m_detailTracksModel->sourceTracks();
    }

    m_ytm->movePlaylistItem(plId, movedTrack.setVideoId, successorSetId,
                            [this, plId, fromIndex, toIndex](bool ok, const QString &, const QString &err) {
                                if (!ok) {
                                    if (m_currentDetail.playlistId == plId) {
                                        m_detailTracksModel->moveTrack(toIndex, fromIndex);
                                        if (m_playlistTracksCache.contains(plId)) {
                                            m_playlistTracksCache[plId] = m_detailTracksModel->sourceTracks();
                                        }
                                    }
                                    emit statusToastRequested(err.isEmpty()
                                                                  ? QStringLiteral("Failed to reorder playlist track")
                                                                  : err);
                                }
                            });
}

void AppController::saveQueueAsPlaylist(const QString &title)
{
    if (title.trimmed().isEmpty() || m_queue->tracks().isEmpty()) {
        return;
    }
    QStringList ids;
    ids.reserve(m_queue->tracks().size());
    for (const auto &t : m_queue->tracks()) {
        ids.append(t.videoId);
    }
    m_ytm->createPlaylist(title.trimmed(), QStringLiteral("Saved from KytMusic queue"), QStringLiteral("PRIVATE"), ids,
                          [this, title](bool ok, const QString &, const QString &err) {
                              if (ok) {
                                  refreshUserPlaylists();
                                  emit statusToastRequested(QStringLiteral("Saved queue as \"%1\"").arg(title));
                              } else if (!err.isEmpty()) {
                                  emit statusToastRequested(err);
                              }
                          });
}

void AppController::checkYtDlp()
{
    m_ytDlpChecking = true;
    emit diagnosticsChanged();

    m_resolver->checkYtDlpVersion([this](const QString &ver, const QString &err) {
        m_ytDlpChecking = false;
        m_ytDlpVersion = ver.isEmpty() ? QStringLiteral("Unavailable (%1)").arg(err) : ver;
        emit diagnosticsChanged();
    });
}

void AppController::clearAllCaches()
{
    if (m_artwork) {
        m_artwork->clearCache();
    }
    if (m_db) {
        m_db->clearSearchHistory();
        m_db->clearLocalHistory();
    }
    if (m_playback) {
        m_playback->clearVersionCaches();
    }
    m_resolvedTrackOverrides.clear();
    m_artworkLookupAttempted.clear();
    emit searchHistoryChanged();
    emit diagnosticsChanged();
    emit statusToastRequested(QStringLiteral("Cleared artwork and local history caches"));
}

void AppController::handleOpenUri(const QString &uri)
{
    if (uri.trimmed().isEmpty()) {
        return;
    }
    const QUrl url(uri.trimmed());
    const QUrlQuery query(url);
    const QString videoId = query.queryItemValue(QStringLiteral("v"));
    if (!videoId.isEmpty()) {
        TrackItem t;
        t.videoId = videoId;
        t.title = QStringLiteral("YouTube Music (%1)").arg(videoId);
        t.playlistId = query.queryItemValue(QStringLiteral("list"));
        m_playback->playTrack(t);
        return;
    }
    const QString listId = query.queryItemValue(QStringLiteral("list"));
    if (!listId.isEmpty()) {
        openDetail(QStringLiteral("VL") + listId);
        return;
    }
    if (uri.startsWith(QStringLiteral("kytmusic://")) && !url.host().isEmpty()) {
        TrackItem t;
        t.videoId = url.host();
        t.title = QStringLiteral("YouTube Music (%1)").arg(t.videoId);
        m_playback->playTrack(t);
    }
}

void AppController::applyResolvedArtworkToModels(const QString &videoId, const TrackItem &upgraded)
{
    if (videoId.isEmpty()) {
        return;
    }
    m_searchTracksModel->updateTrackArtwork(videoId, upgraded);
    m_searchVideosModel->updateTrackArtwork(videoId, upgraded);
    m_libraryTracksModel->updateTrackArtwork(videoId, upgraded);
    m_detailTracksModel->updateTrackArtwork(videoId, upgraded);
    m_discoverHistoryModel->updateTrackArtwork(videoId, upgraded);

    m_homeModel->updateItemArtwork(videoId, upgraded.thumbnailUrl, upgraded.isVideo, upgraded.isExplicit);
    m_searchShelvesModel->updateItemArtwork(videoId, upgraded.thumbnailUrl, upgraded.isVideo, upgraded.isExplicit);
    m_libraryShelvesModel->updateItemArtwork(videoId, upgraded.thumbnailUrl, upgraded.isVideo, upgraded.isExplicit);
    m_detailShelvesModel->updateItemArtwork(videoId, upgraded.thumbnailUrl, upgraded.isVideo, upgraded.isExplicit);
    m_relatedModel->updateItemArtwork(videoId, upgraded.thumbnailUrl, upgraded.isVideo, upgraded.isExplicit);
}

void AppController::applyCachedArtworkOverrides(QList<TrackItem> &tracks) const
{
    const bool anonymous = (m_auth && m_auth->isAnonymousMode());
    for (TrackItem &t : tracks) {
        if (t.videoId.isEmpty()) {
            continue;
        }
        const bool needsArtwork = t.isVideo
                                  || t.thumbnailUrl.isEmpty()
                                  || InnertubeParser::isVideoThumbnailUrl(t.thumbnailUrl);
        if (!needsArtwork) {
            continue;
        }

        std::optional<TrackItem> cached;
        if (m_resolvedTrackOverrides.contains(t.videoId)) {
            cached = m_resolvedTrackOverrides.value(t.videoId);
        } else if (!anonymous && m_db) {
            cached = m_db->trackVersionOverride(t.videoId);
        }
        if (!cached.has_value()) {
            continue;
        }
        if (!cached->thumbnailUrl.isEmpty() && !InnertubeParser::isVideoThumbnailUrl(cached->thumbnailUrl)) {
            t.thumbnailUrl = cached->thumbnailUrl;
        }
        if (t.album.title.isEmpty() && !cached->album.title.isEmpty()) {
            t.album = cached->album;
        }
        if (t.isVideo && !cached->isVideo) {
            t.isVideo = false;
        }
        if (!t.isExplicit && cached->isExplicit) {
            t.isExplicit = true;
        }
    }
}

void AppController::applyCachedArtworkOverrides(QList<HomeShelf> &shelves) const
{
    const bool anonymous = (m_auth && m_auth->isAnonymousMode());
    for (HomeShelf &shelf : shelves) {
        for (ShelfItem &item : shelf.items) {
            if (item.kind != ShelfItem::Kind::Track || item.videoId.isEmpty()) {
                continue;
            }
            const bool needsArtwork = item.isVideo
                                      || item.thumbnailUrl.isEmpty()
                                      || InnertubeParser::isVideoThumbnailUrl(item.thumbnailUrl);
            if (!needsArtwork) {
                continue;
            }
            std::optional<TrackItem> cached;
            if (m_resolvedTrackOverrides.contains(item.videoId)) {
                cached = m_resolvedTrackOverrides.value(item.videoId);
            } else if (!anonymous && m_db) {
                cached = m_db->trackVersionOverride(item.videoId);
            }
            if (!cached.has_value()) {
                continue;
            }
            if (!cached->thumbnailUrl.isEmpty() && !InnertubeParser::isVideoThumbnailUrl(cached->thumbnailUrl)) {
                item.thumbnailUrl = cached->thumbnailUrl;
            }
            if (item.isVideo && !cached->isVideo) {
                item.isVideo = false;
            }
            if (!item.isExplicit && cached->isExplicit) {
                item.isExplicit = true;
            }
        }
    }
}

void AppController::applyCachedMetadata(QList<TrackItem> &tracks) const
{
    for (TrackItem &t : tracks) {
        if (t.videoId.isEmpty() || !m_metadataCache.contains(t.videoId)) {
            continue;
        }
        const TrackItem &meta = m_metadataCache.value(t.videoId);
        if (t.durationSeconds <= 0 && meta.durationSeconds > 0) {
            t.durationSeconds = meta.durationSeconds;
            t.durationText = meta.durationText.isEmpty() ? formatDuration(meta.durationSeconds) : meta.durationText;
        }
        if (t.album.title.isEmpty() && !meta.album.title.isEmpty()) {
            t.album = meta.album;
        }
    }
}

void AppController::applyCachedMetadata(QList<HomeShelf> &shelves) const
{
    for (HomeShelf &shelf : shelves) {
        for (ShelfItem &item : shelf.items) {
            if (item.videoId.isEmpty() || !m_metadataCache.contains(item.videoId)) {
                continue;
            }
            const TrackItem &meta = m_metadataCache.value(item.videoId);
            if (item.durationSeconds <= 0 && meta.durationSeconds > 0) {
                item.durationSeconds = meta.durationSeconds;
                item.durationText = meta.durationText.isEmpty() ? formatDuration(meta.durationSeconds) : meta.durationText;
            }
            if (item.album.title.isEmpty() && !meta.album.title.isEmpty()) {
                item.album = meta.album;
            }
        }
    }
}

void AppController::applyResolvedMetadataToModels(const TrackItem &meta)
{
    if (meta.videoId.isEmpty()) {
        return;
    }
    m_searchTracksModel->updateTrackMetadata(meta.videoId, meta);
    m_searchVideosModel->updateTrackMetadata(meta.videoId, meta);
    m_libraryTracksModel->updateTrackMetadata(meta.videoId, meta);
    m_detailTracksModel->updateTrackMetadata(meta.videoId, meta);
    m_discoverHistoryModel->updateTrackMetadata(meta.videoId, meta);

    m_homeModel->updateItemMetadata(meta.videoId, meta.durationSeconds, meta.durationText, meta.album);
    m_searchShelvesModel->updateItemMetadata(meta.videoId, meta.durationSeconds, meta.durationText, meta.album);
    m_libraryShelvesModel->updateItemMetadata(meta.videoId, meta.durationSeconds, meta.durationText, meta.album);
    m_detailShelvesModel->updateItemMetadata(meta.videoId, meta.durationSeconds, meta.durationText, meta.album);
    m_relatedModel->updateItemMetadata(meta.videoId, meta.durationSeconds, meta.durationText, meta.album);

    if (m_hasSearchTopResult
        && m_searchTopResult.value(QStringLiteral("videoId")).toString() == meta.videoId
        && m_searchTopResult.value(QStringLiteral("durationSeconds")).toInt() <= 0
        && meta.durationSeconds > 0) {
        m_searchTopResult.insert(QStringLiteral("durationSeconds"), meta.durationSeconds);
        m_searchTopResult.insert(QStringLiteral("durationText"),
                                 meta.durationText.isEmpty() ? formatDuration(meta.durationSeconds) : meta.durationText);
        if (m_searchTopResult.value(QStringLiteral("albumTitle")).toString().isEmpty() && !meta.album.title.isEmpty()) {
            m_searchTopResult.insert(QStringLiteral("albumTitle"), meta.album.title);
            m_searchTopResult.insert(QStringLiteral("albumBrowseId"), meta.album.browseId);
        }
        emit searchStateChanged();
    }
}

void AppController::enqueueMissingDurationEnrichment(const QList<TrackItem> &tracks)
{
    if (!m_ytm || tracks.isEmpty()) {
        return;
    }
    if (m_metadataCache.size() > 2000) {
        m_metadataCache.clear();
        m_metadataLookupAttempted.clear();
    }

    QStringList missingIds;
    QSet<QString> seen;
    for (const TrackItem &t : tracks) {
        if (t.videoId.isEmpty() || t.durationSeconds > 0 || !t.durationText.isEmpty()) {
            continue;
        }
        if (PlaybackController::isPrivateOrUploadedTrack(t)) {
            continue;
        }
        if (m_metadataCache.contains(t.videoId)
            || m_metadataLookupAttempted.contains(t.videoId)
            || seen.contains(t.videoId)) {
            continue;
        }
        seen.insert(t.videoId);
        missingIds.append(t.videoId);
    }

    for (int offset = 0; offset < missingIds.size(); offset += 25) {
        const QStringList batch = missingIds.mid(offset, 25);
        for (const QString &id : batch) {
            m_metadataLookupAttempted.insert(id);
        }
        const QPointer<AppController> self(this);
        m_ytm->fetchTrackMetadataBatch(batch, [self](const QList<TrackItem> &resolved, const QString &err) {
            if (!self || !err.isEmpty()) {
                return;
            }
            for (const TrackItem &t : resolved) {
                if (t.videoId.isEmpty() || t.durationSeconds <= 0) {
                    continue;
                }
                self->m_metadataCache.insert(t.videoId, t);
                self->applyResolvedMetadataToModels(t);
            }
        });
    }
}

void AppController::enqueueMissingDurationEnrichment(const QList<HomeShelf> &shelves)
{
    QList<TrackItem> shelfTracks;
    for (const HomeShelf &shelf : shelves) {
        if (!shelf.isTrackShelf) {
            continue;
        }
        for (const ShelfItem &item : shelf.items) {
            if (item.kind == ShelfItem::Kind::Track) {
                shelfTracks.append(item.toTrackItem());
            }
        }
    }
    if (!shelfTracks.isEmpty()) {
        enqueueMissingDurationEnrichment(shelfTracks);
    }
}

void AppController::resetArtworkEnrichmentQueue()
{
    ++m_artworkEnrichGen;
    m_pendingArtworkTracks.clear();
}

void AppController::enqueueVideoArtworkEnrichment(const QList<TrackItem> &tracks, quint64 generation)
{
    if (generation != m_artworkEnrichGen || !m_ytm) {
        return;
    }
    QSet<QString> queuedIds;
    for (const auto &p : std::as_const(m_pendingArtworkTracks)) {
        queuedIds.insert(p.videoId);
    }

    for (const TrackItem &t : tracks) {
        if (m_pendingArtworkTracks.size() >= 25) {
            break;
        }
        if (t.videoId.isEmpty() || t.artists.isEmpty() || PlaybackController::isPrivateOrUploadedTrack(t)) {
            continue;
        }
        const bool needsLookup = t.isVideo
                                 || t.thumbnailUrl.isEmpty()
                                 || InnertubeParser::isVideoThumbnailUrl(t.thumbnailUrl);
        if (!needsLookup) {
            continue;
        }
        if (m_resolvedTrackOverrides.contains(t.videoId)
            || m_artworkLookupAttempted.contains(t.videoId)
            || queuedIds.contains(t.videoId)) {
            continue;
        }
        queuedIds.insert(t.videoId);
        m_pendingArtworkTracks.append(t);
    }
    pumpVideoArtworkEnrichment();
}

void AppController::enqueueVideoArtworkEnrichment(const QList<HomeShelf> &shelves, quint64 generation)
{
    if (generation != m_artworkEnrichGen) {
        return;
    }
    QList<TrackItem> shelfTracks;
    for (const HomeShelf &shelf : shelves) {
        if (!shelf.isTrackShelf) {
            continue;
        }
        for (const ShelfItem &item : shelf.items) {
            if (item.kind == ShelfItem::Kind::Track) {
                shelfTracks.append(item.toTrackItem());
            }
        }
    }
    if (!shelfTracks.isEmpty()) {
        enqueueVideoArtworkEnrichment(shelfTracks, generation);
    }
}

void AppController::pumpVideoArtworkEnrichment()
{
    if (!m_ytm) {
        return;
    }
    const bool preferExplicit = KytMusicSettings::self()->preferExplicitAudio();
    while (m_artworkEnrichInFlight < 2 && !m_pendingArtworkTracks.isEmpty()) {
        const TrackItem track = m_pendingArtworkTracks.takeFirst();
        if (m_artworkLookupAttempted.contains(track.videoId) || track.artists.isEmpty()) {
            continue;
        }
        m_artworkLookupAttempted.insert(track.videoId);
        ++m_artworkEnrichInFlight;

        const QString query = InnertubeParser::normalizeEditionTitle(track.title)
                              + QLatin1Char(' ') + track.artists.first().name;
        const QPointer<AppController> self(this);
        m_ytm->searchTrackVersions(query, InnertubeClient::songsSearchParams(),
                                   [self, track, preferExplicit](const QList<TrackItem> &candidates, const QString &err) {
                                       if (!self) {
                                           return;
                                       }
                                       self->m_artworkEnrichInFlight = qMax(0, self->m_artworkEnrichInFlight - 1);
                                       if (err.isEmpty()) {
                                           const auto match = PlaybackController::findBestOfficialAudioMatch(track, candidates, preferExplicit);
                                           if (match.has_value()
                                               && !match->thumbnailUrl.isEmpty()
                                               && !InnertubeParser::isVideoThumbnailUrl(match->thumbnailUrl)) {
                                               TrackItem upgraded = *match;
                                               if (upgraded.setVideoId.isEmpty()) {
                                                   upgraded.setVideoId = track.setVideoId;
                                               }
                                               if (upgraded.playlistId.isEmpty()) {
                                                   upgraded.playlistId = track.playlistId;
                                               }
                                               if (track.likeStatus != QStringLiteral("INDIFFERENT")) {
                                                   upgraded.likeStatus = track.likeStatus;
                                               }
                                               self->m_resolvedTrackOverrides.insert(track.videoId, upgraded);
                                               const bool anonymous = (self->m_auth && self->m_auth->isAnonymousMode());
                                               if (!anonymous && self->m_db) {
                                                   self->m_db->saveTrackVersionOverride(track.videoId, upgraded, false);
                                               }
                                               self->applyResolvedArtworkToModels(track.videoId, upgraded);
                                           }
                                       }
                                       self->pumpVideoArtworkEnrichment();
                                   });
    }
}

QVariantList AppController::pinnedPlaylists() const
{
    if (m_auth && m_auth->isAnonymousMode()) {
        return {};
    }
    return m_pinnedPlaylists;
}

void AppController::refreshPinnedPlaylists()
{
    m_pinnedPlaylists.clear();
    m_pinnedBrowseIds.clear();
    if (m_db) {
        const QList<PinnedPlaylist> list = m_db->pinnedPlaylists();
        for (const auto &p : list) {
            m_pinnedBrowseIds.insert(p.browseId);
            QVariantMap m{
                {QStringLiteral("browseId"), p.browseId},
                {QStringLiteral("playlistId"), p.playlistId},
                {QStringLiteral("title"), p.title},
                {QStringLiteral("subtitle"), p.subtitle},
                {QStringLiteral("thumbnailUrl"), p.thumbnailUrl},
                {QStringLiteral("imageSource"), artworkUrlFor(p.thumbnailUrl)},
            };
            m_pinnedPlaylists.append(std::move(m));
        }
    }
    emit pinnedPlaylistsChanged();
}

bool AppController::isPlaylistPinned(const QString &browseId) const
{
    if (m_auth && m_auth->isAnonymousMode()) {
        return false;
    }
    const QString clean = browseId.trimmed();
    return !clean.isEmpty() && m_pinnedBrowseIds.contains(clean);
}

void AppController::togglePinPlaylist(const QVariantMap &playlistMap)
{
    if (m_auth && m_auth->isAnonymousMode()) {
        emit statusToastRequested(QStringLiteral("Exit Anonymous mode to pin playlists"));
        return;
    }
    if (!m_db) {
        return;
    }
    QString browseId = playlistMap.value(QStringLiteral("browseId")).toString().trimmed();
    QString playlistId = playlistMap.value(QStringLiteral("playlistId")).toString().trimmed();
    if (playlistId.isEmpty()) {
        playlistId = playlistMap.value(QStringLiteral("rawPlaylistId")).toString().trimmed();
    }
    if (browseId.isEmpty() && !playlistId.isEmpty()) {
        browseId = playlistId.startsWith(QStringLiteral("VL"))
                       ? playlistId
                       : QStringLiteral("VL") + playlistId;
    }
    if (playlistId.isEmpty() && browseId.startsWith(QStringLiteral("VL"))) {
        playlistId = browseId.mid(2);
    }
    if (browseId.isEmpty()) {
        return;
    }

    const QString title = playlistMap.value(QStringLiteral("title")).toString().trimmed();
    const bool currentlyPinned = m_pinnedBrowseIds.contains(browseId);
    if (currentlyPinned) {
        m_db->unpinPlaylist(browseId);
        emit statusToastRequested(title.isEmpty()
                                      ? QStringLiteral("Unpinned playlist from sidebar")
                                      : QStringLiteral("Unpinned \"%1\" from sidebar").arg(title));
    } else {
        PinnedPlaylist p;
        p.browseId = browseId;
        p.playlistId = playlistId;
        p.title = title.isEmpty() ? QStringLiteral("Playlist") : title;
        p.subtitle = playlistMap.value(QStringLiteral("subtitle")).toString().trimmed();
        p.thumbnailUrl = playlistMap.value(QStringLiteral("thumbnailUrl")).toString().trimmed();
        m_db->pinPlaylist(p);
        emit statusToastRequested(QStringLiteral("Pinned \"%1\" to sidebar").arg(p.title));
    }

    refreshPinnedPlaylists();
    if (m_currentDetail.browseId == browseId) {
        m_detailHeader.insert(QStringLiteral("isPinned"), isPlaylistPinned(browseId));
        emit detailStateChanged();
    }
}

void AppController::pinCurrentDetailPlaylist()
{
    if (m_currentDetail.browseId.isEmpty()) {
        return;
    }
    QVariantMap m;
    m.insert(QStringLiteral("browseId"), m_currentDetail.browseId);
    m.insert(QStringLiteral("playlistId"), m_currentDetail.playlistId);
    m.insert(QStringLiteral("title"), m_currentDetail.title);
    m.insert(QStringLiteral("subtitle"), m_currentDetail.subtitle);
    m.insert(QStringLiteral("thumbnailUrl"), m_currentDetail.thumbnailUrl);
    togglePinPlaylist(m);
}

void AppController::unpinPlaylist(const QString &browseId)
{
    const QString clean = browseId.trimmed();
    if (!m_db || clean.isEmpty()) {
        return;
    }
    QString title;
    for (const QVariant &v : std::as_const(m_pinnedPlaylists)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("browseId")).toString() == clean) {
            title = m.value(QStringLiteral("title")).toString();
            break;
        }
    }
    m_db->unpinPlaylist(clean);
    refreshPinnedPlaylists();
    if (m_currentDetail.browseId == clean) {
        m_detailHeader.insert(QStringLiteral("isPinned"), false);
        emit detailStateChanged();
    }
    emit statusToastRequested(title.isEmpty()
                                  ? QStringLiteral("Unpinned playlist from sidebar")
                                  : QStringLiteral("Unpinned \"%1\" from sidebar").arg(title));
}

void AppController::saveDetailPlaylistToLibrary()
{
    if (!m_auth || !m_auth->isSignedIn() || m_auth->isAnonymousMode()) {
        emit statusToastRequested(QStringLiteral("Sign in to save playlists to your library"));
        return;
    }
    const auto &tracks = m_detailTracksModel->tracks();
    if (tracks.isEmpty()) {
        emit statusToastRequested(QStringLiteral("No tracks loaded in this playlist yet"));
        return;
    }
    QStringList videoIds;
    videoIds.reserve(tracks.size());
    for (const auto &t : tracks) {
        if (!t.videoId.isEmpty()) {
            videoIds.append(t.videoId);
        }
    }
    if (videoIds.isEmpty()) {
        return;
    }
    const QString title = m_currentDetail.title.trimmed().isEmpty()
                              ? QStringLiteral("Saved Playlist")
                              : m_currentDetail.title.trimmed();
    const QString browseId = m_currentDetail.browseId;
    m_ytm->createPlaylist(title,
                          m_currentDetail.description,
                          QStringLiteral("PRIVATE"),
                          videoIds,
                          [this, title, browseId](bool ok, const QString &, const QString &err) {
                              if (ok) {
                                  refreshUserPlaylists();
                                  if (m_currentDetail.browseId == browseId) {
                                      m_detailHeader.insert(QStringLiteral("isInLibrary"), true);
                                      emit detailStateChanged();
                                  }
                                  emit statusToastRequested(QStringLiteral("Saved \"%1\" to your library").arg(title));
                              } else if (!err.isEmpty()) {
                                  emit statusToastRequested(err);
                              }
                          });
}

void AppController::registerKnownSavedTracks(const QList<TrackItem> &tracks)
{
    for (const auto &t : tracks) {
        if (!t.videoId.isEmpty()) {
            m_knownSavedVideoIds.insert(t.videoId);
        }
        const QString key = DiscoveryHelper::normalizedTrackKey(t);
        if (!key.isEmpty()) {
            m_knownSavedKeys.insert(key);
        }
    }
}

void AppController::playPureRandomTrack()
{
    const quint64 reqId = ++m_discoverReqId;
    m_discoverLoading = true;
    m_discoverActiveMode = QStringLiteral("pure");
    m_discoverError.clear();
    m_discoverStatus = QStringLiteral("Picking an unbiased random track…");
    emit discoverStateChanged();

    runPureRandomAttempt(reqId, 4);
}

void AppController::runPureRandomAttempt(quint64 reqId, int attemptsLeft)
{
    if (reqId != m_discoverReqId || !m_ytm) {
        return;
    }
    const DiscoveryHelper::RandomSeedQuery seed = DiscoveryHelper::generatePureRandomQuery();
    const QPointer<AppController> self(this);
    m_ytm->searchTracksUnauthenticated(seed.query, InnertubeClient::songsSearchParams(),
                                       [self, reqId, attemptsLeft, seed](const QList<TrackItem> &tracks, const QString &err) {
                                           if (!self || reqId != self->m_discoverReqId) {
                                               return;
                                           }
                                           QList<TrackItem> pool;
                                           QList<TrackItem> audioOnlyPool;
                                           for (const auto &t : tracks) {
                                               if (!t.isValid() || self->m_discoverSessionVideoIds.contains(t.videoId)) {
                                                   continue;
                                               }
                                               pool.append(t);
                                               if (!t.isVideo) {
                                                   audioOnlyPool.append(t);
                                               }
                                           }
                                           const QList<TrackItem> &finalPool = !audioOnlyPool.isEmpty() ? audioOnlyPool : pool;
                                           if (finalPool.isEmpty()) {
                                               if (attemptsLeft > 1) {
                                                   self->runPureRandomAttempt(reqId, attemptsLeft - 1);
                                                   return;
                                               }
                                               self->m_discoverLoading = false;
                                               self->m_discoverStatus.clear();
                                               self->m_discoverError = err.isEmpty()
                                                                           ? QStringLiteral("Could not find a fresh random song right now. Try again.")
                                                                           : err;
                                               emit self->discoverStateChanged();
                                               return;
                                           }

                                           const int pickIdx = static_cast<int>(QRandomGenerator::global()->bounded(static_cast<quint32>(finalPool.size())));
                                           TrackItem chosen = finalPool.at(pickIdx);
                                           self->m_discoverSessionVideoIds.insert(chosen.videoId);
                                           self->m_discoverHistoryModel->prependTrack(chosen, 100);
                                           self->m_discoverLoading = false;
                                           self->m_discoverError.clear();
                                           self->m_discoverStatus = QStringLiteral("Pure Random · Seed: %1").arg(seed.displayLabel);
                                           emit self->discoverStateChanged();

                                           if (self->m_playback) {
                                               self->m_playback->playTrack(chosen);
                                           }
                                       });
}

void AppController::playSmartDiscoveryTrack()
{
    const quint64 reqId = ++m_discoverReqId;
    m_discoverLoading = true;
    m_discoverActiveMode = QStringLiteral("smart");
    m_discoverError.clear();

    if (m_auth && m_auth->isAnonymousMode()) {
        m_discoverLoading = false;
        m_discoverStatus.clear();
        m_discoverError = QStringLiteral("Smart Discovery needs your listening history & liked songs. Exit Anonymous mode or use 100% Pure Random.");
        emit discoverStateChanged();
        return;
    }

    if (m_auth && m_auth->isSignedIn() && !m_likedSongsCached) {
        m_discoverStatus = QStringLiteral("Scanning your Liked Songs & taste profile…");
        emit discoverStateChanged();
        const QPointer<AppController> self(this);
        m_ytm->fetchBrowse(QStringLiteral("VLLM"), QString(), QString(),
                           [self, reqId](const BrowseDetailData &data, const QString &) {
                               if (!self || reqId != self->m_discoverReqId) {
                                   return;
                               }
                               if (!data.tracks.isEmpty()) {
                                   self->m_cachedLikedTracks = data.tracks;
                                   self->m_likedSongsCached = true;
                                   self->registerKnownSavedTracks(data.tracks);
                               }
                               self->startSmartDiscoveryWithTaste(reqId);
                           });
        return;
    }

    m_discoverStatus = QStringLiteral("Finding fresh tracks based on your taste…");
    emit discoverStateChanged();
    startSmartDiscoveryWithTaste(reqId);
}

void AppController::startSmartDiscoveryWithTaste(quint64 reqId)
{
    if (reqId != m_discoverReqId) {
        return;
    }

    QSet<QString> knownIds = m_knownSavedVideoIds;
    QSet<QString> knownKeys = m_knownSavedKeys;
    knownIds.unite(m_discoverSessionVideoIds);

    QList<TrackItem> localHist;
    if (m_db && (!m_auth || !m_auth->isAnonymousMode())) {
        localHist = m_db->localHistory(500);
        for (const auto &t : localHist) {
            if (!t.videoId.isEmpty()) {
                knownIds.insert(t.videoId);
            }
            const QString key = DiscoveryHelper::normalizedTrackKey(t);
            if (!key.isEmpty()) {
                knownKeys.insert(key);
            }
        }
    }

    if (m_queue) {
        for (const auto &t : m_queue->tracks()) {
            if (!t.videoId.isEmpty()) {
                knownIds.insert(t.videoId);
            }
            const QString key = DiscoveryHelper::normalizedTrackKey(t);
            if (!key.isEmpty()) {
                knownKeys.insert(key);
            }
        }
    }

    QList<TrackItem> seeds;
    QSet<QString> seedIds;
    auto addSeed = [&seeds, &seedIds](const TrackItem &t) {
        if (!t.isValid() || seedIds.contains(t.videoId)) {
            return;
        }
        seedIds.insert(t.videoId);
        seeds.append(t);
    };

    for (const auto &t : std::as_const(m_cachedLikedTracks)) {
        addSeed(t);
    }
    for (const auto &t : localHist) {
        if (seeds.size() >= 120) {
            break;
        }
        addSeed(t);
    }
    for (const auto &shelf : m_homeModel->shelves()) {
        for (const auto &item : shelf.items) {
            if (item.kind == ShelfItem::Kind::Track) {
                addSeed(item.toTrackItem());
            }
        }
    }

    if (seeds.isEmpty()) {
        m_discoverLoading = false;
        m_discoverStatus.clear();
        m_discoverError = (m_auth && m_auth->isSignedIn())
                              ? QStringLiteral("No liked songs or listening history found yet. Like or play a few songs, or try 100% Pure Random.")
                              : QStringLiteral("Sign in or play a few tracks first so Smart Discovery learns your taste, or try 100% Pure Random.");
        emit discoverStateChanged();
        return;
    }

    runSmartDiscoveryAttempt(reqId, std::move(seeds), std::move(knownIds), std::move(knownKeys), 4);
}

void AppController::runSmartDiscoveryAttempt(quint64 reqId,
                                             QList<TrackItem> remainingSeeds,
                                             QSet<QString> knownIds,
                                             QSet<QString> knownKeys,
                                             int attemptsLeft)
{
    if (reqId != m_discoverReqId || !m_ytm || remainingSeeds.isEmpty() || attemptsLeft <= 0) {
        if (reqId == m_discoverReqId) {
            m_discoverLoading = false;
            m_discoverStatus.clear();
            m_discoverError = QStringLiteral("All nearby radio tracks were already in your library or history. Try again or pick Pure Random!");
            emit discoverStateChanged();
        }
        return;
    }

    const int seedIdx = static_cast<int>(QRandomGenerator::global()->bounded(static_cast<quint32>(remainingSeeds.size())));
    const TrackItem seed = remainingSeeds.takeAt(seedIdx);
    knownIds.insert(seed.videoId);
    const QString seedKey = DiscoveryHelper::normalizedTrackKey(seed);
    if (!seedKey.isEmpty()) {
        knownKeys.insert(seedKey);
    }

    const QPointer<AppController> self(this);
    m_ytm->fetchNext(seed.videoId,
                     QStringLiteral("RDAMVM") + seed.videoId,
                     QString(),
                     QString(),
                     [self, reqId, remainingSeeds = std::move(remainingSeeds), knownIds, knownKeys, attemptsLeft, seed](
                         const NextQueueData &nextData, const QString &err) mutable {
                         if (!self || reqId != self->m_discoverReqId) {
                             return;
                         }
                         const QList<TrackItem> fresh =
                             err.isEmpty()
                                 ? DiscoveryHelper::filterUnheardCandidates(nextData.tracks, knownIds, knownKeys)
                                 : QList<TrackItem>{};
                         if (fresh.isEmpty()) {
                             if (attemptsLeft > 1 && !remainingSeeds.isEmpty()) {
                                 self->runSmartDiscoveryAttempt(reqId,
                                                                std::move(remainingSeeds),
                                                                std::move(knownIds),
                                                                std::move(knownKeys),
                                                                attemptsLeft - 1);
                                 return;
                             }
                             self->m_discoverLoading = false;
                             self->m_discoverStatus.clear();
                             self->m_discoverError = !err.isEmpty()
                                                         ? err
                                                         : QStringLiteral("No fresh unsaved tracks found from that radio batch. Try clicking Smart Discovery again.");
                             emit self->discoverStateChanged();
                             return;
                         }

                         QList<TrackItem> audioOnlyFresh;
                         for (const auto &t : fresh) {
                             if (!t.isVideo) {
                                 audioOnlyFresh.append(t);
                             }
                         }
                         const QList<TrackItem> &pool = !audioOnlyFresh.isEmpty() ? audioOnlyFresh : fresh;
                         const int topRange = static_cast<int>(std::min<qsizetype>(pool.size(), 12));
                         const int pickIdx = static_cast<int>(QRandomGenerator::global()->bounded(static_cast<quint32>(topRange)));
                         const TrackItem chosen = pool.at(pickIdx);

                         self->m_discoverSessionVideoIds.insert(chosen.videoId);
                         self->m_discoverHistoryModel->prependTrack(chosen, 100);
                         self->m_discoverLoading = false;
                         self->m_discoverError.clear();
                         const QString artistText = seed.artistDisplay();
                         self->m_discoverStatus = artistText.isEmpty()
                                                      ? QStringLiteral("Smart Discovery · Inspired by %1").arg(seed.title)
                                                      : QStringLiteral("Smart Discovery · Inspired by %1 — %2").arg(seed.title, artistText);
                         emit self->discoverStateChanged();

                         if (self->m_playback) {
                             self->m_playback->playTrack(chosen);
                         }
                     });
}

void AppController::clearDiscoverHistory()
{
    m_discoverHistoryModel->clear();
    m_discoverSessionVideoIds.clear();
    m_discoverStatus.clear();
    m_discoverError.clear();
    emit discoverStateChanged();
}

void AppController::downloadDetailAll()
{
    if (!m_downloads) {
        return;
    }
    const auto &tracks = m_detailTracksModel->tracks();
    if (tracks.isEmpty()) {
        emit statusToastRequested(QStringLiteral("No tracks loaded to download"));
        return;
    }
    m_downloads->downloadTracks(tracks);
}

namespace {

QString extractYearFromText(const QString &text)
{
    static const QRegularExpression yearRe(QStringLiteral(R"(\b((?:19|20)\d{2})\b)"));
    const auto m = yearRe.match(text);
    return m.hasMatch() ? m.captured(1) : QString();
}

QString extractArtistFromSubtitle(const QString &subtitle)
{
    static const QRegularExpression splitRe(QStringLiteral(R"(\s*[•·|]\s*)"));
    static const QRegularExpression yearOnlyRe(QStringLiteral(R"(^(?:19|20)\d{2}$)"));
    const QStringList parts = subtitle.split(splitRe, Qt::SkipEmptyParts);
    for (const QString &raw : parts) {
        const QString p = raw.trimmed();
        const QString low = p.toLower();
        if (p.isEmpty()
            || low == QStringLiteral("album")
            || low == QStringLiteral("single")
            || low == QStringLiteral("ep")
            || low == QStringLiteral("explicit")
            || yearOnlyRe.match(p).hasMatch()) {
            continue;
        }
        return p;
    }
    return QString();
}

SavedAlbum albumFromShelfItem(const ShelfItem &item)
{
    SavedAlbum a;
    a.browseId = item.browseId;
    a.playlistId = item.playlistId;
    a.title = item.title;
    a.subtitle = item.subtitle;
    a.thumbnailUrl = item.thumbnailUrl;
    a.isExplicit = item.isExplicit;
    if (!item.artists.isEmpty()) {
        QStringList names;
        for (const auto &ar : item.artists) {
            names.append(ar.name);
        }
        a.artist = names.join(QStringLiteral(", "));
        a.artistBrowseId = item.artists.first().browseId;
    } else {
        a.artist = extractArtistFromSubtitle(item.subtitle);
    }
    a.year = extractYearFromText(item.subtitle);
    return a;
}

SavedAlbum albumFromVariantMapHelper(const QVariantMap &map)
{
    SavedAlbum a;
    a.browseId = map.value(QStringLiteral("browseId")).toString().trimmed();
    a.playlistId = map.value(QStringLiteral("playlistId")).toString().trimmed();
    a.title = map.value(QStringLiteral("title")).toString().trimmed();
    a.subtitle = map.value(QStringLiteral("subtitle")).toString().trimmed();
    a.thumbnailUrl = map.value(QStringLiteral("thumbnailUrl")).toString().trimmed();
    a.isExplicit = map.value(QStringLiteral("isExplicit")).toBool();
    a.artist = map.value(QStringLiteral("artist")).toString().trimmed();
    a.artistBrowseId = map.value(QStringLiteral("artistBrowseId")).toString().trimmed();
    a.year = map.value(QStringLiteral("year")).toString().trimmed();

    if (a.artist.isEmpty()) {
        const QVariantList artistList = map.value(QStringLiteral("artists")).toList();
        QStringList names;
        for (const auto &v : artistList) {
            const QVariantMap am = v.toMap();
            const QString n = am.value(QStringLiteral("name")).toString().trimmed();
            if (!n.isEmpty()) {
                names.append(n);
            }
            if (a.artistBrowseId.isEmpty()) {
                a.artistBrowseId = am.value(QStringLiteral("browseId")).toString().trimmed();
            }
        }
        if (!names.isEmpty()) {
            a.artist = names.join(QStringLiteral(", "));
        } else {
            a.artist = extractArtistFromSubtitle(a.subtitle);
        }
    }
    if (a.year.isEmpty()) {
        a.year = extractYearFromText(a.subtitle);
    }
    return a;
}

} // namespace

QVariantList AppController::libraryAlbums() const
{
    if (m_auth && m_auth->isAnonymousMode()) {
        return {};
    }
    return m_libraryAlbums;
}

void AppController::ingestRemoteAlbumsFromShelves(const QList<HomeShelf> &shelves, bool clearExisting)
{
    if (clearExisting) {
        m_remoteAlbums.clear();
    }
    QSet<QString> seen;
    for (const auto &existing : std::as_const(m_remoteAlbums)) {
        seen.insert(existing.browseId);
    }
    for (const auto &shelf : shelves) {
        for (const auto &item : shelf.items) {
            if (item.browseId.isEmpty() || seen.contains(item.browseId)) {
                continue;
            }
            if (item.kind == ShelfItem::Kind::Album
                || item.browseId.startsWith(QStringLiteral("MPRE"))
                || item.browseId.startsWith(QStringLiteral("OLAK"))) {
                seen.insert(item.browseId);
                m_remoteAlbums.append(albumFromShelfItem(item));
            }
        }
    }
    rebuildLibraryAlbums();
}

void AppController::rebuildLibraryAlbums()
{
    m_libraryAlbums.clear();
    m_savedAlbumIds.clear();

    const bool anonymous = m_auth && m_auth->isAnonymousMode();
    if (anonymous) {
        ++m_savedAlbumsRevision;
        emit libraryAlbumsChanged();
        return;
    }

    QList<SavedAlbum> combined;
    QSet<QString> seen;

    if (m_db) {
        const QList<SavedAlbum> local = m_db->savedAlbums();
        for (const auto &a : local) {
            if (!a.browseId.isEmpty() && !seen.contains(a.browseId)) {
                seen.insert(a.browseId);
                combined.append(a);
            }
        }
    }
    for (const auto &a : std::as_const(m_remoteAlbums)) {
        if (!a.browseId.isEmpty() && !seen.contains(a.browseId)) {
            seen.insert(a.browseId);
            combined.append(a);
        }
    }

    for (const auto &a : std::as_const(combined)) {
        m_savedAlbumIds.insert(a.browseId);
        const QString thumb = ArtworkCache::upgradeArtworkUrl(a.thumbnailUrl, 480);
        m_libraryAlbums.append(QVariantMap{
            {QStringLiteral("browseId"), a.browseId},
            {QStringLiteral("playlistId"), a.playlistId},
            {QStringLiteral("title"), a.title},
            {QStringLiteral("artist"), a.artist},
            {QStringLiteral("artistBrowseId"), a.artistBrowseId},
            {QStringLiteral("subtitle"), a.subtitle.isEmpty() ? a.artist : a.subtitle},
            {QStringLiteral("year"), a.year},
            {QStringLiteral("thumbnailUrl"), a.thumbnailUrl},
            {QStringLiteral("imageSource"), artworkUrlFor(thumb)},
            {QStringLiteral("isExplicit"), a.isExplicit},
            {QStringLiteral("savedAt"), a.savedAt},
            {QStringLiteral("kind"), QStringLiteral("album")},
        });
    }

    ++m_savedAlbumsRevision;
    emit libraryAlbumsChanged();
}

bool AppController::isAlbumSaved(const QString &browseId) const
{
    if (m_auth && m_auth->isAnonymousMode()) {
        return false;
    }
    const QString clean = browseId.trimmed();
    return !clean.isEmpty() && m_savedAlbumIds.contains(clean);
}

void AppController::toggleSaveAlbum(const QVariantMap &albumMap)
{
    if (m_auth && m_auth->isAnonymousMode()) {
        emit statusToastRequested(QStringLiteral("Exit Anonymous mode to save albums"));
        return;
    }
    SavedAlbum album = albumFromVariantMapHelper(albumMap);
    if (album.browseId.isEmpty()) {
        return;
    }

    const bool currentlySaved = isAlbumSaved(album.browseId);
    const bool saveNow = !currentlySaved;

    if (saveNow) {
        if (m_db) {
            m_db->saveAlbum(album);
        }
        emit statusToastRequested(album.title.isEmpty()
                                      ? QStringLiteral("Saved album to library")
                                      : QStringLiteral("Saved \"%1\" to Albums").arg(album.title));
    } else {
        if (m_db) {
            m_db->removeSavedAlbum(album.browseId);
        }
        for (int i = m_remoteAlbums.size() - 1; i >= 0; --i) {
            if (m_remoteAlbums.at(i).browseId == album.browseId) {
                m_remoteAlbums.removeAt(i);
            }
        }
        emit statusToastRequested(album.title.isEmpty()
                                      ? QStringLiteral("Removed album from library")
                                      : QStringLiteral("Removed \"%1\" from Albums").arg(album.title));
    }

    rebuildLibraryAlbums();
    if (m_currentDetail.browseId == album.browseId) {
        m_detailHeader.insert(QStringLiteral("isSaved"), isAlbumSaved(album.browseId));
        emit detailStateChanged();
    }

    // Best-effort sync to YouTube Music account
    if (m_ytm && m_auth && m_auth->isSignedIn()) {
        const QString browseId = album.browseId;
        if (!album.playlistId.isEmpty()) {
            m_ytm->ratePlaylist(album.playlistId, saveNow, [](bool, const QString &, const QString &) {});
        } else {
            const QPointer<AppController> self(this);
            m_ytm->fetchBrowse(browseId, QString(), QString(),
                               [self, saveNow](const BrowseDetailData &data, const QString &err) {
                                   if (!self || !err.isEmpty() || data.playlistId.isEmpty()) {
                                       return;
                                   }
                                   self->m_ytm->ratePlaylist(data.playlistId, saveNow,
                                                             [](bool, const QString &, const QString &) {});
                               });
        }
    }
}

void AppController::toggleSaveCurrentDetailAlbum()
{
    if (!m_currentDetail.isAlbum || m_currentDetail.browseId.isEmpty()) {
        return;
    }
    QVariantMap m{
        {QStringLiteral("browseId"), m_currentDetail.browseId},
        {QStringLiteral("playlistId"), m_currentDetail.playlistId},
        {QStringLiteral("title"), m_currentDetail.title},
        {QStringLiteral("subtitle"), m_currentDetail.subtitle},
        {QStringLiteral("year"), extractYearFromText(m_currentDetail.subtitle)},
        {QStringLiteral("thumbnailUrl"), m_currentDetail.thumbnailUrl},
        {QStringLiteral("isExplicit"), m_currentDetail.isExplicit},
    };
    const QString artistSub = extractArtistFromSubtitle(m_currentDetail.subtitle);
    if (!artistSub.isEmpty()) {
        m.insert(QStringLiteral("artist"), artistSub);
    } else if (!m_detailTracksModel->tracks().isEmpty()) {
        const TrackItem &first = m_detailTracksModel->tracks().first();
        m.insert(QStringLiteral("artist"), first.artistDisplay());
        if (!first.artists.isEmpty()) {
            m.insert(QStringLiteral("artistBrowseId"), first.artists.first().browseId);
        }
    }
    toggleSaveAlbum(m);
}

void AppController::playAlbumFromCard(const QVariantMap &albumMap, bool shuffled, bool playNext)
{
    const QString browseId = albumMap.value(QStringLiteral("browseId")).toString().trimmed();
    if (browseId.isEmpty() || !m_ytm) {
        return;
    }
    const QString title = albumMap.value(QStringLiteral("title")).toString().trimmed();
    const QPointer<AppController> self(this);
    m_ytm->fetchBrowse(browseId, QString(), QString(),
                       [self, shuffled, playNext, title](const BrowseDetailData &data, const QString &err) {
                           if (!self) {
                               return;
                           }
                           if (!err.isEmpty() || data.tracks.isEmpty()) {
                               emit self->statusToastRequested(err.isEmpty()
                                                                   ? QStringLiteral("No playable tracks found in album")
                                                                   : err);
                               return;
                           }
                           if (playNext && self->m_queue) {
                               for (int i = data.tracks.size() - 1; i >= 0; --i) {
                                   self->m_queue->playNext(data.tracks.at(i));
                               }
                               emit self->statusToastRequested(QStringLiteral("Playing \"%1\" next").arg(
                                   title.isEmpty() ? data.title : title));
                           } else if (shuffled && self->m_playback) {
                               self->m_playback->playTrackListShuffled(data.tracks, data.playlistId);
                           } else if (self->m_playback) {
                               self->m_playback->playTrackList(data.tracks, 0, data.playlistId);
                           }
                       });
}

void AppController::startAlbumRadioFromCard(const QVariantMap &albumMap)
{
    const QString browseId = albumMap.value(QStringLiteral("browseId")).toString().trimmed();
    if (browseId.isEmpty() || !m_ytm || !m_playback) {
        return;
    }
    const QPointer<AppController> self(this);
    m_ytm->fetchBrowse(browseId, QString(), QString(),
                       [self](const BrowseDetailData &data, const QString &err) {
                           if (!self || !self->m_playback) {
                               return;
                           }
                           if (!err.isEmpty()) {
                               emit self->statusToastRequested(err);
                               return;
                           }
                           const QString vid = data.tracks.isEmpty() ? QString() : data.tracks.first().videoId;
                           const QString radio = !data.radioPlaylistId.isEmpty()
                                                     ? data.radioPlaylistId
                                                     : (!vid.isEmpty() ? QStringLiteral("RDAMVM") + vid : data.playlistId);
                           if (!vid.isEmpty() || !radio.isEmpty()) {
                               self->m_playback->startRadio(vid, radio);
                           }
                       });
}

void AppController::preparePlaylistPickerForTrack(const QVariantMap &trackMap)
{
    m_pickerTargetTrack = trackFromMap(trackMap);
    const quint64 reqId = ++m_pickerReqId;

    if (m_auth && m_auth->isSignedIn() && m_userPlaylists.isEmpty()) {
        refreshUserPlaylists();
    }
    rebuildPickerPlaylistsForCurrentTrack();

    if (!m_ytm || !m_pickerTargetTrack.isValid() || !m_auth || !m_auth->isSignedIn()) {
        return;
    }

    for (const QVariant &v : std::as_const(m_userPlaylists)) {
        const QVariantMap pm = v.toMap();
        const QString plId = pm.value(QStringLiteral("rawPlaylistId")).toString();
        QString browseId = pm.value(QStringLiteral("browseId")).toString();
        if (browseId.isEmpty() && !plId.isEmpty()) {
            browseId = QStringLiteral("VL") + plId;
        }
        if (plId.isEmpty() || browseId.isEmpty() || m_playlistTracksCache.contains(plId)) {
            continue;
        }
        const QPointer<AppController> self(this);
        m_ytm->fetchBrowse(browseId, QString(), QString(),
                           [self, reqId, plId](const BrowseDetailData &data, const QString &err) {
                               if (!self || reqId != self->m_pickerReqId) {
                                   return;
                               }
                               if (err.isEmpty()) {
                                   self->m_playlistTracksCache.insert(plId, data.tracks);
                               } else {
                                   self->m_playlistTracksCache.insert(plId, {});
                               }
                               self->rebuildPickerPlaylistsForCurrentTrack();
                           });
    }
}

void AppController::rebuildPickerPlaylistsForCurrentTrack()
{
    QVariantList out;
    out.reserve(m_userPlaylists.size());
    for (const QVariant &v : std::as_const(m_userPlaylists)) {
        QVariantMap m = v.toMap();
        const QString plId = m.value(QStringLiteral("rawPlaylistId")).toString();
        const bool cached = !plId.isEmpty() && m_playlistTracksCache.contains(plId);
        const bool dup = cached && m_pickerTargetTrack.isValid()
                         && DiscoveryHelper::playlistContainsTrack(m_playlistTracksCache.value(plId),
                                                                   m_pickerTargetTrack);
        m.insert(QStringLiteral("checking"), !plId.isEmpty() && !cached);
        m.insert(QStringLiteral("alreadyContains"), dup);
        out.append(std::move(m));
    }
    m_pickerPlaylists = std::move(out);
    emit pickerPlaylistsChanged();
}

void AppController::loadListeningStats(const QString &timeframe)
{
    if (!timeframe.isEmpty()) {
        const QString tf = timeframe.trimmed().toLower();
        if (tf == QStringLiteral("7d") || tf == QStringLiteral("30d") || tf == QStringLiteral("all")) {
            m_statsTimeframe = tf;
        }
    }

    auto formatDurationHuman = [](qint64 secs) -> QString {
        if (secs <= 0) {
            return QStringLiteral("0m");
        }
        if (secs < 60) {
            return QStringLiteral("< 1m");
        }
        const qint64 totalMins = secs / 60;
        const qint64 hours = totalMins / 60;
        const qint64 mins = totalMins % 60;
        if (hours > 0) {
            return mins > 0 ? QStringLiteral("%1h %2m").arg(hours).arg(mins) : QStringLiteral("%1h").arg(hours);
        }
        return QStringLiteral("%1m").arg(totalMins);
    };

    const ListeningStatsSummary summary = m_db ? m_db->queryListeningStats(m_statsTimeframe, 10) : ListeningStatsSummary{};

    qint64 maxDailySec = 0;
    for (const auto &d : summary.dailyActivity) {
        if (d.totalListenedSeconds > maxDailySec) {
            maxDailySec = d.totalListenedSeconds;
        }
    }

    QVariantList dailyList;
    dailyList.reserve(summary.dailyActivity.size());
    for (const auto &d : summary.dailyActivity) {
        dailyList.append(QVariantMap{
            {QStringLiteral("dateIso"), d.dateIso},
            {QStringLiteral("dayLabel"), d.dayLabel},
            {QStringLiteral("playCount"), d.playCount},
            {QStringLiteral("listenedSeconds"), d.totalListenedSeconds},
            {QStringLiteral("minutes"), qRound(d.totalListenedSeconds / 60.0)},
            {QStringLiteral("ratio"), maxDailySec > 0 ? static_cast<double>(d.totalListenedSeconds) / static_cast<double>(maxDailySec) : 0.0},
        });
    }

    QVariantList tracksList;
    tracksList.reserve(summary.topTracks.size());
    for (int i = 0; i < summary.topTracks.size(); ++i) {
        const auto &t = summary.topTracks.at(i);
        QVariantList artists;
        if (!t.artist.isEmpty()) {
            artists.append(QVariantMap{
                {QStringLiteral("name"), t.artist},
                {QStringLiteral("browseId"), t.artistBrowseId},
            });
        }
        tracksList.append(QVariantMap{
            {QStringLiteral("rank"), i + 1},
            {QStringLiteral("videoId"), t.videoId},
            {QStringLiteral("title"), t.title},
            {QStringLiteral("artistDisplay"), t.artist},
            {QStringLiteral("artists"), artists},
            {QStringLiteral("primaryArtistBrowseId"), t.artistBrowseId},
            {QStringLiteral("albumTitle"), t.album},
            {QStringLiteral("albumBrowseId"), t.albumBrowseId},
            {QStringLiteral("thumbnailUrl"), t.thumbnailUrl},
            {QStringLiteral("imageSource"), artworkUrlFor(t.thumbnailUrl)},
            {QStringLiteral("durationSeconds"), t.durationSeconds},
            {QStringLiteral("durationText"), t.durationSeconds > 0 ? formatDuration(t.durationSeconds) : QString()},
            {QStringLiteral("playCount"), t.playCount},
            {QStringLiteral("listenedSeconds"), t.totalListenedSeconds},
            {QStringLiteral("listenedFormatted"), formatDurationHuman(t.totalListenedSeconds)},
        });
    }

    QVariantList artistsList;
    artistsList.reserve(summary.topArtists.size());
    for (int i = 0; i < summary.topArtists.size(); ++i) {
        const auto &a = summary.topArtists.at(i);
        artistsList.append(QVariantMap{
            {QStringLiteral("rank"), i + 1},
            {QStringLiteral("name"), a.artist},
            {QStringLiteral("browseId"), a.artistBrowseId},
            {QStringLiteral("thumbnailUrl"), a.thumbnailUrl},
            {QStringLiteral("imageSource"), artworkUrlFor(a.thumbnailUrl)},
            {QStringLiteral("playCount"), a.playCount},
            {QStringLiteral("uniqueTracks"), a.uniqueTracks},
            {QStringLiteral("listenedSeconds"), a.totalListenedSeconds},
            {QStringLiteral("listenedFormatted"), formatDurationHuman(a.totalListenedSeconds)},
        });
    }

    QVariantList albumsList;
    albumsList.reserve(summary.topAlbums.size());
    for (int i = 0; i < summary.topAlbums.size(); ++i) {
        const auto &al = summary.topAlbums.at(i);
        albumsList.append(QVariantMap{
            {QStringLiteral("rank"), i + 1},
            {QStringLiteral("title"), al.album},
            {QStringLiteral("browseId"), al.albumBrowseId},
            {QStringLiteral("artist"), al.artist},
            {QStringLiteral("artistBrowseId"), al.artistBrowseId},
            {QStringLiteral("thumbnailUrl"), al.thumbnailUrl},
            {QStringLiteral("imageSource"), artworkUrlFor(al.thumbnailUrl)},
            {QStringLiteral("playCount"), al.playCount},
            {QStringLiteral("listenedSeconds"), al.totalListenedSeconds},
            {QStringLiteral("listenedFormatted"), formatDurationHuman(al.totalListenedSeconds)},
        });
    }

    m_listeningStats = QVariantMap{
        {QStringLiteral("timeframe"), m_statsTimeframe},
        {QStringLiteral("totalListenedSeconds"), summary.totalListenedSeconds},
        {QStringLiteral("totalListenedFormatted"), formatDurationHuman(summary.totalListenedSeconds)},
        {QStringLiteral("totalPlays"), summary.totalPlays},
        {QStringLiteral("uniqueTracks"), summary.uniqueTracks},
        {QStringLiteral("uniqueArtists"), summary.uniqueArtists},
        {QStringLiteral("uniqueAlbums"), summary.uniqueAlbums},
        {QStringLiteral("maxDailySeconds"), maxDailySec},
        {QStringLiteral("maxDailyMinutes"), qRound(maxDailySec / 60.0)},
        {QStringLiteral("dailyActivity"), dailyList},
        {QStringLiteral("topTracks"), tracksList},
        {QStringLiteral("topArtists"), artistsList},
        {QStringLiteral("topAlbums"), albumsList},
    };
    emit listeningStatsChanged();
}

void AppController::clearListeningStats()
{
    if (m_db) {
        m_db->clearListeningStats();
    }
    loadListeningStats();
    emit statusToastRequested(QStringLiteral("Listening stats cleared"));
}

QVariantList AppController::libraryArtists() const
{
    if (m_auth && m_auth->isAnonymousMode()) {
        return {};
    }
    return m_libraryArtists;
}

bool AppController::isArtistFollowed(const QString &channelId) const
{
    const QString clean = channelId.trimmed();
    return !clean.isEmpty() && m_followedArtistIds.contains(clean);
}

void AppController::rebuildLibraryArtists()
{
    QVariantList out;
    QSet<QString> seen;

    auto appendFrom = [this, &out, &seen](const QList<ShelfItem> &src, bool fromSubscribed) {
        for (const ShelfItem &it : src) {
            QString bId = it.browseId.trimmed();
            if (bId.startsWith(QStringLiteral("MPLAUC"))) {
                bId = bId.mid(4);
            }
            if (bId.isEmpty() || seen.contains(bId)) {
                continue;
            }
            seen.insert(bId);
            QVariantMap m = it.toVariantMap();
            m.insert(QStringLiteral("browseId"), bId);
            m.insert(QStringLiteral("kind"), QStringLiteral("artist"));
            m.insert(QStringLiteral("imageSource"), artworkUrlFor(it.thumbnailUrl));
            m.insert(QStringLiteral("isSubscribed"), fromSubscribed || m_followedArtistIds.contains(bId));
            out.append(std::move(m));
        }
    };

    appendFrom(m_subscribedArtists, true);
    appendFrom(m_corpusTrackArtists, false);

    m_libraryArtists = std::move(out);
    emit libraryArtistsChanged();
}

void AppController::toggleFollowArtist(const QString &channelId, const QString &artistName, bool currentlyFollowing)
{
    if (m_auth && m_auth->isAnonymousMode()) {
        emit statusToastRequested(QStringLiteral("Exit Anonymous mode to follow artists"));
        return;
    }
    if (!m_auth || !m_auth->isSignedIn() || !m_ytm) {
        emit statusToastRequested(QStringLiteral("Sign in to follow or unfollow artists"));
        return;
    }
    QString cleanId = channelId.trimmed();
    if (cleanId.startsWith(QStringLiteral("MPLAUC"))) {
        cleanId = cleanId.mid(4);
    }
    if (cleanId.isEmpty()) {
        return;
    }
    const bool followNow = !currentlyFollowing;
    const QPointer<AppController> self(this);
    m_ytm->setArtistSubscribed(cleanId, followNow,
                               [self, cleanId, artistName, followNow](bool ok, const QString &, const QString &err) {
                                   if (!self) {
                                       return;
                                   }
                                   if (!ok) {
                                       if (!err.isEmpty()) {
                                           emit self->statusToastRequested(err);
                                       }
                                       return;
                                   }
                                   if (followNow) {
                                       self->m_followedArtistIds.insert(cleanId);
                                       bool alreadyInSub = false;
                                       for (const ShelfItem &it : std::as_const(self->m_subscribedArtists)) {
                                           if (it.browseId == cleanId) {
                                               alreadyInSub = true;
                                               break;
                                           }
                                       }
                                       if (!alreadyInSub) {
                                           ShelfItem found;
                                           found.kind = ShelfItem::Kind::Artist;
                                           found.browseId = cleanId;
                                           found.title = artistName;
                                           for (const ShelfItem &it : std::as_const(self->m_corpusTrackArtists)) {
                                               if (it.browseId == cleanId) {
                                                   found = it;
                                                   break;
                                               }
                                           }
                                           self->m_subscribedArtists.prepend(found);
                                       }
                                       emit self->statusToastRequested(artistName.isEmpty()
                                                                           ? QStringLiteral("Followed artist")
                                                                           : QStringLiteral("Followed %1").arg(artistName));
                                   } else {
                                       self->m_followedArtistIds.remove(cleanId);
                                       for (int i = self->m_subscribedArtists.size() - 1; i >= 0; --i) {
                                           if (self->m_subscribedArtists.at(i).browseId == cleanId) {
                                               self->m_subscribedArtists.removeAt(i);
                                           }
                                       }
                                       emit self->statusToastRequested(artistName.isEmpty()
                                                                           ? QStringLiteral("Unfollowed artist")
                                                                           : QStringLiteral("Unfollowed %1").arg(artistName));
                                   }
                                   self->rebuildLibraryArtists();
                               });
}

void AppController::rebuildTriageTracksVariant()
{
    QVariantList out;
    out.reserve(m_triageTrackItems.size());
    for (const TrackItem &t : std::as_const(m_triageTrackItems)) {
        QVariantMap m = t.toVariantMap();
        m.insert(QStringLiteral("imageSource"), artworkUrlFor(t.thumbnailUrl));
        m.insert(QStringLiteral("highResImageSource"), highResArtworkUrlFor(t.thumbnailUrl));
        out.append(std::move(m));
    }
    m_triageTracks = std::move(out);
    emit triageStateChanged();
}

void AppController::prepareLikedTriage()
{
    QList<TrackItem> src;
    if (m_activeLibraryTab == 0 && !m_libraryTracksModel->sourceTracks().isEmpty()) {
        src = m_libraryTracksModel->sourceTracks();
    } else if (!m_cachedLikedTracks.isEmpty()) {
        src = m_cachedLikedTracks;
    }

    QList<TrackItem> dedup;
    QSet<QString> seen;
    for (const TrackItem &t : std::as_const(src)) {
        if (t.videoId.isEmpty() || seen.contains(t.videoId)) {
            continue;
        }
        seen.insert(t.videoId);
        dedup.append(t);
    }
    m_triageTrackItems = std::move(dedup);
    if (m_activeLibraryTab == 0 && !m_libraryContinuation.isEmpty()) {
        m_likedContinuation = m_libraryContinuation;
    }
    rebuildTriageTracksVariant();
}

void AppController::loadAllLikedForTriage()
{
    if (m_triageLoadingAll || !m_ytm || m_likedContinuation.isEmpty()) {
        return;
    }
    if (!m_auth || !m_auth->isSignedIn() || m_auth->isAnonymousMode()) {
        return;
    }
    const quint64 gen = ++m_triageLoadGen;
    m_triageLoadingAll = true;
    emit triageStateChanged();
    fetchNextLikedTriagePage(gen, 40);
}

void AppController::fetchNextLikedTriagePage(quint64 gen, int remainingPages)
{
    if (gen != m_triageLoadGen || remainingPages <= 0 || m_likedContinuation.isEmpty() || !m_ytm) {
        if (gen == m_triageLoadGen) {
            m_triageLoadingAll = false;
            emit triageStateChanged();
        }
        return;
    }
    const QString cont = m_likedContinuation;
    const QPointer<AppController> self(this);
    m_ytm->fetchBrowse(QStringLiteral("VLLM"), QString(), cont,
                       [self, gen, remainingPages](const BrowseDetailData &data, const QString &err) {
                           if (!self || gen != self->m_triageLoadGen) {
                               return;
                           }
                           if (!err.isEmpty()) {
                               self->m_triageLoadingAll = false;
                               emit self->triageStateChanged();
                               emit self->statusToastRequested(err);
                               return;
                           }
                           QSet<QString> seen;
                           for (const TrackItem &existing : std::as_const(self->m_triageTrackItems)) {
                               seen.insert(existing.videoId);
                           }
                           QList<TrackItem> added;
                           for (const TrackItem &t : data.tracks) {
                               if (t.videoId.isEmpty() || seen.contains(t.videoId)) {
                                   continue;
                               }
                               seen.insert(t.videoId);
                               added.append(t);
                           }
                           if (!added.isEmpty()) {
                               self->applyCachedArtworkOverrides(added);
                               self->applyCachedMetadata(added);
                               self->m_triageTrackItems.append(added);
                               self->m_cachedLikedTracks.append(added);
                               self->registerKnownSavedTracks(added);
                               if (self->m_activeLibraryTab == 0) {
                                   self->m_libraryTracksModel->appendTracks(added);
                               }
                           }
                           self->m_likedContinuation = data.continuation;
                           if (self->m_activeLibraryTab == 0) {
                               self->m_libraryContinuation = data.continuation;
                               emit self->libraryStateChanged();
                           }
                           self->rebuildTriageTracksVariant();

                           if (!data.continuation.isEmpty() && remainingPages > 1) {
                               self->fetchNextLikedTriagePage(gen, remainingPages - 1);
                           } else {
                               self->m_triageLoadingAll = false;
                               emit self->triageStateChanged();
                           }
                       });
}

void AppController::cancelTriageLoad()
{
    ++m_triageLoadGen;
    if (m_triageLoadingAll) {
        m_triageLoadingAll = false;
        emit triageStateChanged();
    }
}

void AppController::previewTriageTrack(const QVariantMap &trackMap)
{
    const TrackItem t = trackFromMap(trackMap);
    if (t.isValid() && m_playback) {
        m_playback->playTrack(t);
    }
}

void AppController::applyLikedTriageRemovals(const QStringList &videoIds)
{
    if (m_triageApplying || !m_ytm) {
        return;
    }
    if (!m_auth || !m_auth->isSignedIn() || m_auth->isAnonymousMode()) {
        emit statusToastRequested(QStringLiteral("Sign in to update Liked Songs"));
        return;
    }
    QStringList uniqueIds;
    QSet<QString> seen;
    for (const QString &raw : videoIds) {
        const QString id = raw.trimmed();
        if (!id.isEmpty() && !seen.contains(id)) {
            seen.insert(id);
            uniqueIds.append(id);
        }
    }
    if (uniqueIds.isEmpty()) {
        emit triageApplyCompleted(0, 0);
        return;
    }
    m_triageApplying = true;
    m_triageApplyDone = 0;
    m_triageApplyTotal = uniqueIds.size();
    emit triageStateChanged();
    applyNextLikedTriageRemoval(uniqueIds, 0, 0);
}

void AppController::applyNextLikedTriageRemoval(QStringList remainingIds, int removedCount, int failedCount)
{
    if (remainingIds.isEmpty() || !m_ytm) {
        m_triageApplying = false;
        rebuildTriageTracksVariant();
        emit triageApplyCompleted(removedCount, failedCount);
        if (failedCount > 0) {
            emit statusToastRequested(QStringLiteral("Removed %1 track(s) (%2 failed)").arg(removedCount).arg(failedCount));
        } else {
            emit statusToastRequested(QStringLiteral("Removed %1 track(s) from Liked Songs").arg(removedCount));
        }
        return;
    }

    const QString vid = remainingIds.takeFirst();
    const QPointer<AppController> self(this);
    m_ytm->rateTrack(vid, QStringLiteral("INDIFFERENT"),
                     [self, vid, remainingIds, removedCount, failedCount](bool ok, const QString &, const QString &) {
                         if (!self) {
                             return;
                         }
                         int nextRemoved = removedCount;
                         int nextFailed = failedCount;
                         if (ok) {
                             ++nextRemoved;
                             self->m_knownSavedVideoIds.remove(vid);
                             for (int i = self->m_cachedLikedTracks.size() - 1; i >= 0; --i) {
                                 if (self->m_cachedLikedTracks.at(i).videoId == vid) {
                                     self->m_cachedLikedTracks.removeAt(i);
                                 }
                             }
                             for (int i = self->m_triageTrackItems.size() - 1; i >= 0; --i) {
                                 if (self->m_triageTrackItems.at(i).videoId == vid) {
                                     self->m_triageTrackItems.removeAt(i);
                                 }
                             }
                             if (self->m_activeLibraryTab == 0) {
                                 self->m_libraryTracksModel->removeBySetOrVideoId(QString(), vid);
                             }
                             self->m_searchTracksModel->updateLikeStatus(vid, QStringLiteral("INDIFFERENT"));
                             self->m_searchVideosModel->updateLikeStatus(vid, QStringLiteral("INDIFFERENT"));
                             self->m_detailTracksModel->updateLikeStatus(vid, QStringLiteral("INDIFFERENT"));
                             self->m_discoverHistoryModel->updateLikeStatus(vid, QStringLiteral("INDIFFERENT"));
                             if (self->m_queue) {
                                 self->m_queue->updateTrackRating(vid, QStringLiteral("INDIFFERENT"));
                             }
                         } else {
                             ++nextFailed;
                         }
                         ++self->m_triageApplyDone;
                         emit self->triageStateChanged();

                         if (remainingIds.isEmpty()) {
                             self->applyNextLikedTriageRemoval(remainingIds, nextRemoved, nextFailed);
                         } else {
                             QTimer::singleShot(60, self, [self, remainingIds, nextRemoved, nextFailed]() {
                                 if (self) {
                                     self->applyNextLikedTriageRemoval(remainingIds, nextRemoved, nextFailed);
                                 }
                             });
                         }
                     });
}

} // namespace KytMusic
