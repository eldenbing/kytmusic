#include "AppController.h"

#include "auth/AuthManager.h"
#include "cache/ArtworkCache.h"
#include "cache/CacheDatabase.h"
#include "kytmusic.h"
#include "models/LyricsModel.h"
#include "models/QueueModel.h"
#include "models/ShelfListModel.h"
#include "models/TrackListModel.h"
#include "player/MpvController.h"
#include "player/PlaybackController.h"
#include "player/QueueManager.h"
#include "player/StreamResolver.h"
#include "ytm/InnertubeClient.h"
#include "ytm/InnertubeParser.h"
#include "ytm/LyricsParser.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QLocale>
#include <QPointer>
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
    , m_searchShelvesModel(new ShelfListModel(this))
    , m_libraryTracksModel(new TrackListModel(this))
    , m_libraryShelvesModel(new ShelfListModel(this))
    , m_detailTracksModel(new TrackListModel(this))
    , m_detailShelvesModel(new ShelfListModel(this))
    , m_relatedModel(new ShelfListModel(this))
    , m_queueModel(new QueueModel(queue, this))
    , m_lyricsModel(new LyricsModel(playback, this))
{
    connect(m_auth, &AuthManager::authStateChanged, this, [this]() {
        if (m_resolver) {
            m_resolver->clearCache();
        }
        m_searchCache.clear();
        m_searchCacheOrder.clear();
        resetArtworkEnrichmentQueue();
        m_artworkLookupAttempted.clear();
        emit searchHistoryChanged();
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
        m_libraryTracksModel->updateLikeStatus(videoId, rating);
        m_detailTracksModel->updateLikeStatus(videoId, rating);
    });
    connect(m_playback, &PlaybackController::trackVersionResolved, this,
            [this](const QString &originalVideoId, const TrackItem &upgraded) {
                if (!originalVideoId.isEmpty() && !upgraded.thumbnailUrl.isEmpty()
                    && !InnertubeParser::isVideoThumbnailUrl(upgraded.thumbnailUrl)) {
                    m_resolvedTrackOverrides.insert(originalVideoId, upgraded);
                }
                applyResolvedArtworkToModels(originalVideoId, upgraded);
            });
}

void AppController::startup()
{
    m_playback->restoreSession();
    if (!m_auth || !m_auth->isInitializing()) {
        loadHome();
        refreshUserPlaylists();
    }
    QTimer::singleShot(2500, this, &AppController::checkYtDlp);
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
        m_homeModel->setShelves(shelves);
        m_homeContinuation = data.continuation;
        emit homeStateChanged();
        resetArtworkEnrichmentQueue();
        enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);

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
        m_homeModel->appendShelves(shelves);
        m_homeContinuation = data.continuation;
        emit homeStateChanged();
        enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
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
            m_homeModel->appendShelves(shelves);
            m_homeContinuation = data.continuation;
            enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
        } else {
            m_homeContinuation.clear();
        }
        emit homeStateChanged();
    });
}

void AppController::requestSearchSuggestions(const QString &query)
{
    if (query.trimmed().isEmpty()) {
        m_searchSuggestions.clear();
        emit searchSuggestionsChanged();
        return;
    }
    m_ytm->fetchSearchSuggestions(query, [this](const QList<SearchSuggestion> &list, const QString &err) {
        if (!err.isEmpty()) {
            return;
        }
        m_searchSuggestions.clear();
        for (const auto &s : list) {
            m_searchSuggestions.append(s.toVariantMap());
        }
        emit searchSuggestionsChanged();
    });
}

void AppController::applySearchResults(const SearchResultsData &data)
{
    m_searchFilters.clear();
    for (const auto &f : data.filters) {
        if (f.label.trimmed().compare(QStringLiteral("Videos"), Qt::CaseInsensitive) == 0) {
            continue;
        }
        m_searchFilters.append(f.toVariantMap());
    }
    m_hasSearchTopResult = data.hasTopResult;
    m_searchTopResult = data.topResult.toVariantMap();
    if (data.hasTopResult) {
        m_searchTopResult.insert(QStringLiteral("imageSource"), artworkUrlFor(data.topResult.thumbnailUrl));
    }
    QList<TrackItem> tracks = data.tracks;
    QList<HomeShelf> shelves = data.shelves;
    applyCachedArtworkOverrides(tracks);
    applyCachedArtworkOverrides(shelves);
    m_searchTracksModel->setTracks(tracks);
    m_searchShelvesModel->setShelves(shelves);
    m_searchContinuation = data.continuation;
    enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
    enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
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
    m_searchSuggestions.clear();
    emit searchSuggestionsChanged();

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
    }
    m_hasSearchTopResult = false;
    m_searchTopResult.clear();
    m_searchTracksModel->clear();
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
                          QList<HomeShelf> shelves = data.shelves;
                          applyCachedArtworkOverrides(tracks);
                          applyCachedArtworkOverrides(shelves);
                          m_searchTracksModel->appendTracks(tracks);
                          m_searchShelvesModel->appendShelves(shelves);
                          m_searchContinuation = data.continuation;
                          enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
                          enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
                      } else {
                          m_searchContinuation.clear();
                      }
                      emit searchStateChanged();
                  });
}

void AppController::clearSearchHistory()
{
    if (m_db) {
        m_db->clearSearchHistory();
        emit searchHistoryChanged();
    }
}

void AppController::loadLibraryTab(int tabIndex)
{
    m_libraryEverLoaded = true;
    m_activeLibraryTab = tabIndex;
    m_libraryError.clear();
    m_libraryContinuation.clear();
    m_libraryBrowseId.clear();
    m_libraryPlaylistId.clear();
    m_libraryTracksModel->clear();
    m_libraryShelvesModel->clear();

    if (tabIndex == 4 && m_auth && m_auth->isAnonymousMode()) {
        // Never surface persisted local history while browsing anonymously
        emit libraryStateChanged();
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

    QString browseId = QStringLiteral("FEmusic_liked_videos");
    switch (tabIndex) {
    case 0:
        browseId = QStringLiteral("FEmusic_liked_videos");
        break;
    case 1:
        browseId = QStringLiteral("FEmusic_liked_playlists");
        break;
    case 2:
        browseId = QStringLiteral("FEmusic_library_corpus_track_artists");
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
        m_libraryTracksModel->setTracks(tracks);
        m_libraryShelvesModel->setShelves(shelves);
        emit libraryStateChanged();
        resetArtworkEnrichmentQueue();
        enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
        enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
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
                               m_libraryTracksModel->appendTracks(tracks);
                               m_libraryShelvesModel->appendShelves(shelves);
                               m_libraryContinuation = data.continuation;
                               enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
                               enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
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
            {QStringLiteral("isSubscribed"), data.isSubscribed},
            {QStringLiteral("subscribeChannelId"), data.subscribeChannelId},
        };
        QList<TrackItem> tracks = data.tracks;
        QList<HomeShelf> shelves = data.shelves;
        applyCachedArtworkOverrides(tracks);
        applyCachedArtworkOverrides(shelves);
        m_detailTracksModel->setTracks(tracks);
        m_detailShelvesModel->setShelves(shelves);
        emit detailStateChanged();
        emit navigateToDetailRequested(data.title);
        resetArtworkEnrichmentQueue();
        enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
        enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);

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
                               m_detailTracksModel->appendTracks(tracks);
                               m_detailShelvesModel->appendShelves(shelves);
                               m_detailContinuation = data.continuation;
                               enqueueVideoArtworkEnrichment(tracks, m_artworkEnrichGen);
                               enqueueVideoArtworkEnrichment(shelves, m_artworkEnrichGen);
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
    m_libraryTracksModel->updateLikeStatus(videoId, rating);
    m_detailTracksModel->updateLikeStatus(videoId, rating);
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
    m_ytm->addPlaylistItems(playlistId, {videoId}, [this](bool ok, const QString &, const QString &err) {
        if (ok) {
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
    m_ytm->removePlaylistItem(m_currentDetail.playlistId, t.videoId, t.setVideoId,
                              [this, index](bool ok, const QString &, const QString &err) {
                                  if (ok) {
                                      m_detailTracksModel->removeAt(index);
                                      emit statusToastRequested(QStringLiteral("Removed track from playlist"));
                                  } else if (!err.isEmpty()) {
                                      emit statusToastRequested(err);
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
    m_libraryTracksModel->updateTrackArtwork(videoId, upgraded);
    m_detailTracksModel->updateTrackArtwork(videoId, upgraded);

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

} // namespace KytMusic
