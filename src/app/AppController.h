#pragma once

#include "cache/CacheDatabase.h"
#include "models/LyricsModel.h"
#include "models/QueueModel.h"
#include "models/ShelfListModel.h"
#include "models/TrackListModel.h"
#include "ytm/YtmTypes.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

namespace KytMusic {

class ArtworkCache;
class AuthManager;
class CacheDatabase;
class DownloadManager;
class InnertubeClient;
class MpvController;
class PlaybackController;
class QueueManager;
class StreamResolver;

class AppController : public QObject
{
    Q_OBJECT

    // Models
    Q_PROPERTY(KytMusic::ShelfListModel *homeModel READ homeModel CONSTANT)
    Q_PROPERTY(KytMusic::TrackListModel *searchTracksModel READ searchTracksModel CONSTANT)
    Q_PROPERTY(KytMusic::TrackListModel *searchVideosModel READ searchVideosModel CONSTANT)
    Q_PROPERTY(KytMusic::ShelfListModel *searchShelvesModel READ searchShelvesModel CONSTANT)
    Q_PROPERTY(KytMusic::TrackListModel *libraryTracksModel READ libraryTracksModel CONSTANT)
    Q_PROPERTY(KytMusic::ShelfListModel *libraryShelvesModel READ libraryShelvesModel CONSTANT)
    Q_PROPERTY(KytMusic::TrackListModel *detailTracksModel READ detailTracksModel CONSTANT)
    Q_PROPERTY(KytMusic::ShelfListModel *detailShelvesModel READ detailShelvesModel CONSTANT)
    Q_PROPERTY(KytMusic::ShelfListModel *relatedModel READ relatedModel CONSTANT)
    Q_PROPERTY(KytMusic::QueueModel *queueModel READ queueModel CONSTANT)
    Q_PROPERTY(KytMusic::LyricsModel *lyricsModel READ lyricsModel CONSTANT)
    Q_PROPERTY(KytMusic::TrackListModel *discoverHistoryModel READ discoverHistoryModel CONSTANT)

    // Home state
    Q_PROPERTY(QVariantList homeChips READ homeChips NOTIFY homeStateChanged)
    Q_PROPERTY(bool homeLoading READ homeLoading NOTIFY homeStateChanged)
    Q_PROPERTY(QString homeError READ homeError NOTIFY homeStateChanged)
    Q_PROPERTY(bool hasMoreHome READ hasMoreHome NOTIFY homeStateChanged)

    // Search state
    Q_PROPERTY(QVariantList searchSuggestions READ searchSuggestions NOTIFY searchSuggestionsChanged)
    Q_PROPERTY(QStringList searchHistory READ searchHistory NOTIFY searchHistoryChanged)
    Q_PROPERTY(QVariantList searchFilters READ searchFilters NOTIFY searchStateChanged)
    Q_PROPERTY(QVariantMap searchTopResult READ searchTopResult NOTIFY searchStateChanged)
    Q_PROPERTY(bool hasSearchTopResult READ hasSearchTopResult NOTIFY searchStateChanged)
    Q_PROPERTY(bool searchLoading READ searchLoading NOTIFY searchStateChanged)
    Q_PROPERTY(QString searchError READ searchError NOTIFY searchStateChanged)
    Q_PROPERTY(bool hasMoreSearch READ hasMoreSearch NOTIFY searchStateChanged)
    Q_PROPERTY(QString lastSearchQuery READ lastSearchQuery NOTIFY searchStateChanged)
    Q_PROPERTY(QString lastSearchParams READ lastSearchParams NOTIFY searchStateChanged)

    // Library state
    Q_PROPERTY(bool libraryLoading READ libraryLoading NOTIFY libraryStateChanged)
    Q_PROPERTY(QString libraryError READ libraryError NOTIFY libraryStateChanged)
    Q_PROPERTY(int activeLibraryTab READ activeLibraryTab NOTIFY libraryStateChanged)
    Q_PROPERTY(bool hasMoreLibrary READ hasMoreLibrary NOTIFY libraryStateChanged)
    Q_PROPERTY(QVariantList userPlaylists READ userPlaylists NOTIFY userPlaylistsChanged)
    Q_PROPERTY(QVariantList pickerPlaylists READ pickerPlaylists NOTIFY pickerPlaylistsChanged)
    Q_PROPERTY(QVariantList pinnedPlaylists READ pinnedPlaylists NOTIFY pinnedPlaylistsChanged)
    Q_PROPERTY(QVariantList libraryAlbums READ libraryAlbums NOTIFY libraryAlbumsChanged)
    Q_PROPERTY(int savedAlbumsRevision READ savedAlbumsRevision NOTIFY libraryAlbumsChanged)
    Q_PROPERTY(QVariantList libraryArtists READ libraryArtists NOTIFY libraryArtistsChanged)

    // Liked Songs Triage state
    Q_PROPERTY(QVariantList triageTracks READ triageTracks NOTIFY triageStateChanged)
    Q_PROPERTY(bool triageLoadingAll READ triageLoadingAll NOTIFY triageStateChanged)
    Q_PROPERTY(int triageLoadedCount READ triageLoadedCount NOTIFY triageStateChanged)
    Q_PROPERTY(bool triageHasMore READ triageHasMore NOTIFY triageStateChanged)
    Q_PROPERTY(bool triageApplying READ triageApplying NOTIFY triageStateChanged)
    Q_PROPERTY(int triageApplyDone READ triageApplyDone NOTIFY triageStateChanged)
    Q_PROPERTY(int triageApplyTotal READ triageApplyTotal NOTIFY triageStateChanged)

    // Discover state
    Q_PROPERTY(bool discoverLoading READ discoverLoading NOTIFY discoverStateChanged)
    Q_PROPERTY(QString discoverActiveMode READ discoverActiveMode NOTIFY discoverStateChanged)
    Q_PROPERTY(QString discoverStatus READ discoverStatus NOTIFY discoverStateChanged)
    Q_PROPERTY(QString discoverError READ discoverError NOTIFY discoverStateChanged)

    // Detail state
    Q_PROPERTY(QVariantMap detailHeader READ detailHeader NOTIFY detailStateChanged)
    Q_PROPERTY(bool detailLoading READ detailLoading NOTIFY detailStateChanged)
    Q_PROPERTY(QString detailError READ detailError NOTIFY detailStateChanged)
    Q_PROPERTY(bool hasMoreDetail READ hasMoreDetail NOTIFY detailStateChanged)

    // Related state
    Q_PROPERTY(bool relatedLoading READ relatedLoading NOTIFY relatedStateChanged)

    // Track Version Picker state
    Q_PROPERTY(QVariantList trackVersions READ trackVersions NOTIFY trackVersionsChanged)
    Q_PROPERTY(bool trackVersionsLoading READ trackVersionsLoading NOTIFY trackVersionsChanged)
    Q_PROPERTY(QString trackVersionsError READ trackVersionsError NOTIFY trackVersionsChanged)
    Q_PROPERTY(QVariantMap versionSourceTrack READ versionSourceTrack NOTIFY trackVersionsChanged)

    // Diagnostics
    Q_PROPERTY(QString ytDlpVersion READ ytDlpVersion NOTIFY diagnosticsChanged)
    Q_PROPERTY(bool ytDlpChecking READ ytDlpChecking NOTIFY diagnosticsChanged)
    Q_PROPERTY(QString artworkCacheSize READ artworkCacheSize NOTIFY diagnosticsChanged)

    // Listening Stats
    Q_PROPERTY(QString statsTimeframe READ statsTimeframe NOTIFY listeningStatsChanged)
    Q_PROPERTY(QVariantMap listeningStats READ listeningStats NOTIFY listeningStatsChanged)

public:
    AppController(AuthManager *auth,
                  CacheDatabase *db,
                  ArtworkCache *artwork,
                  InnertubeClient *ytm,
                  StreamResolver *resolver,
                  MpvController *mpv,
                  QueueManager *queue,
                  PlaybackController *playback,
                  QObject *parent = nullptr);

    void startup();
    void setDownloadManager(DownloadManager *downloads);

    ShelfListModel *homeModel() const { return m_homeModel; }
    TrackListModel *searchTracksModel() const { return m_searchTracksModel; }
    TrackListModel *searchVideosModel() const { return m_searchVideosModel; }
    ShelfListModel *searchShelvesModel() const { return m_searchShelvesModel; }
    TrackListModel *libraryTracksModel() const { return m_libraryTracksModel; }
    ShelfListModel *libraryShelvesModel() const { return m_libraryShelvesModel; }
    TrackListModel *detailTracksModel() const { return m_detailTracksModel; }
    ShelfListModel *detailShelvesModel() const { return m_detailShelvesModel; }
    ShelfListModel *relatedModel() const { return m_relatedModel; }
    QueueModel *queueModel() const { return m_queueModel; }
    LyricsModel *lyricsModel() const { return m_lyricsModel; }
    TrackListModel *discoverHistoryModel() const { return m_discoverHistoryModel; }

    QVariantList homeChips() const { return m_homeChips; }
    bool homeLoading() const { return m_homeLoading; }
    QString homeError() const { return m_homeError; }
    bool hasMoreHome() const { return !m_homeContinuation.isEmpty(); }

    QVariantList searchSuggestions() const { return m_searchSuggestions; }
    QStringList searchHistory() const;
    QVariantList searchFilters() const { return m_searchFilters; }
    QVariantMap searchTopResult() const { return m_searchTopResult; }
    bool hasSearchTopResult() const { return m_hasSearchTopResult; }
    bool searchLoading() const { return m_searchLoading; }
    QString searchError() const { return m_searchError; }
    bool hasMoreSearch() const { return !m_searchContinuation.isEmpty(); }
    QString lastSearchQuery() const { return m_lastSearchQuery; }
    QString lastSearchParams() const { return m_lastSearchParams; }

    bool libraryLoading() const { return m_libraryLoading; }
    QString libraryError() const { return m_libraryError; }
    int activeLibraryTab() const { return m_activeLibraryTab; }
    bool hasMoreLibrary() const { return !m_libraryContinuation.isEmpty(); }
    QVariantList userPlaylists() const { return m_userPlaylists; }
    QVariantList pickerPlaylists() const { return m_pickerPlaylists; }
    QVariantList pinnedPlaylists() const;
    QVariantList libraryAlbums() const;
    int savedAlbumsRevision() const { return m_savedAlbumsRevision; }
    QVariantList libraryArtists() const;

    QVariantList triageTracks() const { return m_triageTracks; }
    bool triageLoadingAll() const { return m_triageLoadingAll; }
    int triageLoadedCount() const { return m_triageTrackItems.size(); }
    bool triageHasMore() const { return !m_likedContinuation.isEmpty(); }
    bool triageApplying() const { return m_triageApplying; }
    int triageApplyDone() const { return m_triageApplyDone; }
    int triageApplyTotal() const { return m_triageApplyTotal; }

    bool discoverLoading() const { return m_discoverLoading; }
    QString discoverActiveMode() const { return m_discoverActiveMode; }
    QString discoverStatus() const { return m_discoverStatus; }
    QString discoverError() const { return m_discoverError; }

    QVariantMap detailHeader() const { return m_detailHeader; }
    bool detailLoading() const { return m_detailLoading; }
    QString detailError() const { return m_detailError; }
    bool hasMoreDetail() const { return !m_detailContinuation.isEmpty(); }

    bool relatedLoading() const { return m_relatedLoading; }

    QVariantList trackVersions() const { return m_trackVersions; }
    bool trackVersionsLoading() const { return m_trackVersionsLoading; }
    QString trackVersionsError() const { return m_trackVersionsError; }
    QVariantMap versionSourceTrack() const { return m_versionSourceTrack; }

    QString ytDlpVersion() const { return m_ytDlpVersion; }
    bool ytDlpChecking() const { return m_ytDlpChecking; }
    QString artworkCacheSize() const;

    QString statsTimeframe() const { return m_statsTimeframe; }
    QVariantMap listeningStats() const { return m_listeningStats; }

    // Navigation & Data fetching
    Q_INVOKABLE void loadHome(const QString &params = QString());
    Q_INVOKABLE void loadMoreHome();
    Q_INVOKABLE void requestSearchSuggestions(const QString &query);
    Q_INVOKABLE void clearSearchSuggestions();
    Q_INVOKABLE void performSearch(const QString &query, const QString &params = QString());
    Q_INVOKABLE void loadMoreSearch();
    Q_INVOKABLE void clearSearchResults();
    Q_INVOKABLE void removeSearchHistoryItem(const QString &query);
    Q_INVOKABLE void clearSearchHistory();
    Q_INVOKABLE QString songsSearchParams() const;
    Q_INVOKABLE void loadLibraryTab(int tabIndex);
    Q_INVOKABLE void loadMoreLibrary();
    Q_INVOKABLE void refreshUserPlaylists();
    Q_INVOKABLE void openDetail(const QString &browseId, const QString &params = QString());
    Q_INVOKABLE void loadMoreDetail();
    Q_INVOKABLE void toggleDetailSubscribe();
    Q_INVOKABLE void loadRelated(const QString &browseId);
    Q_INVOKABLE void ensureRelatedLoaded();

    // Playback & Queue actions from QML
    Q_INVOKABLE void playTrackFromMap(const QVariantMap &trackMap);
    Q_INVOKABLE void playTrackModelAt(KytMusic::TrackListModel *model, int index, const QString &playlistId = QString());
    Q_INVOKABLE void playNextFromMap(const QVariantMap &trackMap);
    Q_INVOKABLE void enqueueFromMap(const QVariantMap &trackMap);
    Q_INVOKABLE void playShelfItem(const QVariantMap &itemMap);
    Q_INVOKABLE void playLibraryAll(bool shuffled = false);
    Q_INVOKABLE void playDetailAll(bool shuffled = false);
    Q_INVOKABLE void startDetailRadio();
    Q_INVOKABLE void searchTrackVersions(const QVariantMap &trackMap);
    Q_INVOKABLE void selectTrackVersion(const QVariantMap &sourceTrackMap,
                                            const QVariantMap &chosenVersionMap,
                                            bool rememberOverride);
    Q_INVOKABLE void rateTrack(const QString &videoId, const QString &rating);
    Q_INVOKABLE void copyTrackLink(const QString &videoId);
    Q_INVOKABLE void copyBrowseLink(const QString &browseId, const QString &playlistId = QString());
    Q_INVOKABLE void copyText(const QString &text, const QString &label = QString());
    Q_INVOKABLE QString artworkUrlFor(const QString &url) const;
    Q_INVOKABLE QString highResArtworkUrlFor(const QString &url) const;

    // Pinned playlists, Saved Albums & Library save
    Q_INVOKABLE bool isPlaylistPinned(const QString &browseId) const;
    Q_INVOKABLE void togglePinPlaylist(const QVariantMap &playlistMap);
    Q_INVOKABLE void pinCurrentDetailPlaylist();
    Q_INVOKABLE void unpinPlaylist(const QString &browseId);
    Q_INVOKABLE void saveDetailPlaylistToLibrary();
    Q_INVOKABLE void downloadDetailAll();

    Q_INVOKABLE bool isAlbumSaved(const QString &browseId) const;
    Q_INVOKABLE void toggleSaveAlbum(const QVariantMap &albumMap);
    Q_INVOKABLE void toggleSaveCurrentDetailAlbum();
    Q_INVOKABLE void playAlbumFromCard(const QVariantMap &albumMap, bool shuffled = false, bool playNext = false);
    Q_INVOKABLE void startAlbumRadioFromCard(const QVariantMap &albumMap);

    // Artists follow & Liked Songs Triage
    Q_INVOKABLE bool isArtistFollowed(const QString &channelId) const;
    Q_INVOKABLE void toggleFollowArtist(const QString &channelId, const QString &artistName, bool currentlyFollowing);
    Q_INVOKABLE void prepareLikedTriage();
    Q_INVOKABLE void loadAllLikedForTriage();
    Q_INVOKABLE void cancelTriageLoad();
    Q_INVOKABLE void previewTriageTrack(const QVariantMap &trackMap);
    Q_INVOKABLE void applyLikedTriageRemovals(const QStringList &videoIds);

    // Playlist duplicate check & editing
    Q_INVOKABLE void preparePlaylistPickerForTrack(const QVariantMap &trackMap);
    Q_INVOKABLE void moveTrackInDetailPlaylist(int fromIndex, int toIndex);

    // Discover / Random modes
    Q_INVOKABLE void playPureRandomTrack();
    Q_INVOKABLE void playSmartDiscoveryTrack();
    Q_INVOKABLE void clearDiscoverHistory();

    // Playlist management
    Q_INVOKABLE void createPlaylist(const QString &title, const QString &description, const QString &privacy, const QString &initialVideoId = QString());
    Q_INVOKABLE void deletePlaylist(const QString &playlistId);
    Q_INVOKABLE void renamePlaylist(const QString &playlistId, const QString &newTitle);
    Q_INVOKABLE void addTrackToPlaylist(const QString &playlistId, const QString &videoId);
    Q_INVOKABLE void removeTrackFromDetailPlaylist(int index);
    Q_INVOKABLE void saveQueueAsPlaylist(const QString &title);

    // Diagnostics & URI handling
    Q_INVOKABLE void checkYtDlp();
    Q_INVOKABLE void clearAllCaches();
    Q_INVOKABLE void handleOpenUri(const QString &uri);

    // Listening Stats
    Q_INVOKABLE void loadListeningStats(const QString &timeframe = QString());
    Q_INVOKABLE void clearListeningStats();

signals:
    void homeStateChanged();
    void searchSuggestionsChanged();
    void searchHistoryChanged();
    void searchStateChanged();
    void libraryStateChanged();
    void userPlaylistsChanged();
    void pickerPlaylistsChanged();
    void libraryAlbumsChanged();
    void libraryArtistsChanged();
    void triageStateChanged();
    void triageApplyCompleted(int removedCount, int failedCount);
    void pinnedPlaylistsChanged();
    void discoverStateChanged();
    void detailStateChanged();
    void relatedStateChanged();
    void trackVersionsChanged();
    void diagnosticsChanged();
    void listeningStatsChanged();

    void navigateToDetailRequested(const QString &title);
    void navigateToSearchRequested(const QString &query);
    void statusToastRequested(const QString &message);

private:
    static TrackItem trackFromMap(const QVariantMap &map);
    void openDetailInternal(const QString &browseId, const QString &params, bool allowExplicitRedirect);
    void autoLoadHomeContinuations(quint64 reqId, int remainingPages);
    void fetchRemainingForShuffle(const QString &browseId,
                                  const QString &continuation,
                                  bool isLibrary,
                                  const QString &expectedPlaylistId,
                                  quint64 gen,
                                  int remainingPages);
    void applySearchResults(const SearchResultsData &data);
    void applyResolvedArtworkToModels(const QString &videoId, const TrackItem &upgraded);
    void applyCachedArtworkOverrides(QList<TrackItem> &tracks) const;
    void applyCachedArtworkOverrides(QList<HomeShelf> &shelves) const;
    void applyCachedMetadata(QList<TrackItem> &tracks) const;
    void applyCachedMetadata(QList<HomeShelf> &shelves) const;
    void applyResolvedMetadataToModels(const TrackItem &meta);
    void enqueueMissingDurationEnrichment(const QList<TrackItem> &tracks);
    void enqueueMissingDurationEnrichment(const QList<HomeShelf> &shelves);
    void resetArtworkEnrichmentQueue();
    void enqueueVideoArtworkEnrichment(const QList<TrackItem> &tracks, quint64 generation);
    void enqueueVideoArtworkEnrichment(const QList<HomeShelf> &shelves, quint64 generation);
    void pumpVideoArtworkEnrichment();
    void refreshPinnedPlaylists();
    void rebuildLibraryAlbums();
    void rebuildLibraryArtists();
    void rebuildTriageTracksVariant();
    void fetchNextLikedTriagePage(quint64 gen, int remainingPages);
    void applyNextLikedTriageRemoval(QStringList remainingIds, int removedCount, int failedCount);
    void ingestRemoteAlbumsFromShelves(const QList<HomeShelf> &shelves, bool clearExisting);
    void rebuildPickerPlaylistsForCurrentTrack();
    void registerKnownSavedTracks(const QList<TrackItem> &tracks);
    void runPureRandomAttempt(quint64 reqId, int attemptsLeft);
    void startSmartDiscoveryWithTaste(quint64 reqId);
    void runSmartDiscoveryAttempt(quint64 reqId,
                                  QList<TrackItem> remainingSeeds,
                                  QSet<QString> knownIds,
                                  QSet<QString> knownKeys,
                                  int attemptsLeft);

    AuthManager *m_auth = nullptr;
    CacheDatabase *m_db = nullptr;
    ArtworkCache *m_artwork = nullptr;
    InnertubeClient *m_ytm = nullptr;
    StreamResolver *m_resolver = nullptr;
    MpvController *m_mpv = nullptr;
    QueueManager *m_queue = nullptr;
    PlaybackController *m_playback = nullptr;
    DownloadManager *m_downloads = nullptr;

    ShelfListModel *m_homeModel = nullptr;
    TrackListModel *m_searchTracksModel = nullptr;
    TrackListModel *m_searchVideosModel = nullptr;
    ShelfListModel *m_searchShelvesModel = nullptr;
    TrackListModel *m_libraryTracksModel = nullptr;
    ShelfListModel *m_libraryShelvesModel = nullptr;
    TrackListModel *m_detailTracksModel = nullptr;
    ShelfListModel *m_detailShelvesModel = nullptr;
    ShelfListModel *m_relatedModel = nullptr;
    QueueModel *m_queueModel = nullptr;
    LyricsModel *m_lyricsModel = nullptr;
    TrackListModel *m_discoverHistoryModel = nullptr;

    QVariantList m_homeChips;
    QString m_homeParams;
    QString m_homeContinuation;
    bool m_homeLoading = false;
    QString m_homeError;
    quint64 m_homeReqId = 0;

    QVariantList m_searchSuggestions;
    quint64 m_suggestReqId = 0;
    QVariantList m_searchFilters;
    QVariantMap m_searchTopResult;
    bool m_hasSearchTopResult = false;
    QString m_lastSearchQuery;
    QString m_lastSearchParams;
    QString m_searchContinuation;
    bool m_searchLoading = false;
    QString m_searchError;
    quint64 m_searchReqId = 0;
    QHash<QString, SearchResultsData> m_searchCache;
    QStringList m_searchCacheOrder;

    int m_activeLibraryTab = 0;
    bool m_libraryEverLoaded = false;
    QString m_libraryBrowseId;
    QString m_libraryPlaylistId;
    QString m_libraryContinuation;
    bool m_libraryLoading = false;
    QString m_libraryError;
    quint64 m_libraryReqId = 0;
    quint64 m_shuffleFetchGen = 0;
    QVariantList m_userPlaylists;
    QVariantList m_pickerPlaylists;
    TrackItem m_pickerTargetTrack;
    quint64 m_pickerReqId = 0;
    QHash<QString, QList<TrackItem>> m_playlistTracksCache;
    QVariantList m_pinnedPlaylists;
    QSet<QString> m_pinnedBrowseIds;
    QList<SavedAlbum> m_remoteAlbums;
    QVariantList m_libraryAlbums;
    QSet<QString> m_savedAlbumIds;
    int m_savedAlbumsRevision = 0;

    QList<ShelfItem> m_subscribedArtists;
    QList<ShelfItem> m_corpusTrackArtists;
    QSet<QString> m_followedArtistIds;
    QVariantList m_libraryArtists;
    QString m_artistsSubContinuation;
    QString m_artistsTrackContinuation;
    int m_artistsPendingFetches = 0;

    QString m_likedContinuation;
    QList<TrackItem> m_triageTrackItems;
    QVariantList m_triageTracks;
    bool m_triageLoadingAll = false;
    quint64 m_triageLoadGen = 0;
    bool m_triageApplying = false;
    int m_triageApplyDone = 0;
    int m_triageApplyTotal = 0;

    bool m_discoverLoading = false;
    QString m_discoverActiveMode;
    QString m_discoverStatus;
    QString m_discoverError;
    quint64 m_discoverReqId = 0;
    QSet<QString> m_discoverSessionVideoIds;
    QSet<QString> m_knownSavedVideoIds;
    QSet<QString> m_knownSavedKeys;
    QList<TrackItem> m_cachedLikedTracks;
    bool m_likedSongsCached = false;

    BrowseDetailData m_currentDetail;
    QVariantMap m_detailHeader;
    QString m_detailContinuation;
    bool m_detailLoading = false;
    QString m_detailError;
    quint64 m_detailReqId = 0;

    bool m_relatedLoading = false;
    QString m_pendingRelatedBrowseId;
    bool m_relatedLoadedForCurrent = false;
    QVariantList m_trackVersions;
    bool m_trackVersionsLoading = false;
    QString m_trackVersionsError;
    QVariantMap m_versionSourceTrack;
    quint64 m_versionReqId = 0;

    bool m_lastAnonymousMode = false;
    QString m_ytDlpVersion = QStringLiteral("Not checked");
    bool m_ytDlpChecking = false;
    QTimer m_diagnosticsTimer;

    QHash<QString, TrackItem> m_resolvedTrackOverrides;
    QSet<QString> m_artworkLookupAttempted;
    QList<TrackItem> m_pendingArtworkTracks;
    QHash<QString, TrackItem> m_metadataCache;
    QSet<QString> m_metadataLookupAttempted;
    quint64 m_artworkEnrichGen = 0;
    int m_artworkEnrichInFlight = 0;

    QString m_statsTimeframe = QStringLiteral("30d");
    QVariantMap m_listeningStats;
};

} // namespace KytMusic
