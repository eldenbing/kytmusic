#pragma once

#include "YtmTypes.h"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <functional>

class QNetworkAccessManager;

namespace KytMusic {

class AuthManager;

class InnertubeClient : public QObject
{
    Q_OBJECT

public:
    explicit InnertubeClient(AuthManager *auth, QObject *parent = nullptr);

    using HomeCallback = std::function<void(const HomePageData &, const QString &error)>;
    using SearchCallback = std::function<void(const SearchResultsData &, const QString &error)>;
    using TrackListCallback = std::function<void(const QList<TrackItem> &, const QString &error)>;
    using SuggestionsCallback = std::function<void(const QList<SearchSuggestion> &, const QString &error)>;
    using BrowseCallback = std::function<void(const BrowseDetailData &, const QString &error)>;
    using NextCallback = std::function<void(const NextQueueData &, const QString &error)>;
    using LyricsCallback = std::function<void(const LyricsLookupResult &, const QString &error)>;
    using CreditsCallback = std::function<void(const CreditsData &, const QString &error)>;
    using MutationCallback = std::function<void(bool ok, const QString &resultId, const QString &error)>;

    void fetchHome(const QString &params, const QString &continuation, HomeCallback cb);
    void fetchSearchSuggestions(const QString &query, SuggestionsCallback cb);
    void search(const QString &query, const QString &params, const QString &continuation, SearchCallback cb);
    void searchTrackVersions(const QString &query, const QString &params, TrackListCallback cb);
    void searchTracksUnauthenticated(const QString &query, const QString &params, TrackListCallback cb);
    void fetchBrowse(const QString &browseId, const QString &params, const QString &continuation, BrowseCallback cb);
    void fetchNext(const QString &videoId,
                   const QString &playlistId,
                   const QString &params,
                   const QString &continuation,
                   NextCallback cb);
    void fetchTrackMetadataBatch(const QStringList &videoIds, TrackListCallback cb);
    void fetchLyrics(const TrackItem &track, const QString &lyricsBrowseId, LyricsCallback cb);
    void searchLyricsManual(const QString &title,
                            const QString &artist,
                            int durationSeconds,
                            const LyricsData &fallbackLyrics,
                            bool collectAll,
                            LyricsCallback cb);
    void fetchCredits(const QString &creditsBrowseId, CreditsCallback cb);

    void rateTrack(const QString &videoId, const QString &rating, MutationCallback cb);
    void ratePlaylist(const QString &playlistId, bool save, MutationCallback cb);
    void setArtistSubscribed(const QString &channelId, bool subscribe, MutationCallback cb);
    void createPlaylist(const QString &title,
                        const QString &description,
                        const QString &privacyStatus,
                        const QStringList &videoIds,
                        MutationCallback cb);
    void deletePlaylist(const QString &playlistId, MutationCallback cb);
    void renamePlaylist(const QString &playlistId, const QString &newTitle, MutationCallback cb);
    void addPlaylistItems(const QString &playlistId, const QStringList &videoIds, MutationCallback cb);
    void removePlaylistItem(const QString &playlistId,
                            const QString &videoId,
                            const QString &setVideoId,
                            MutationCallback cb);
    void movePlaylistItem(const QString &playlistId,
                          const QString &setVideoId,
                          const QString &successorSetVideoId,
                          MutationCallback cb);

    void reportPlaybackStart(const QString &videoId, const QString &cpn);
    void reportWatchtime(const QString &videoId, const QString &cpn, double positionSeconds);

    static QString generateCpn();
    static int responseLoggedInState(const QJsonObject &root);
    static QString songsSearchParams();

private:
    using JsonCallback = std::function<void(const QJsonObject &, const QString &error)>;

    void postInnertube(const QString &endpoint,
                       const QJsonObject &body,
                       const QString &continuation,
                       JsonCallback cb,
                       bool unauthenticated = false);
    void fetchLrcLib(const TrackItem &track,
                     LyricsData fallbackLyrics,
                     bool collectAll,
                     LyricsCallback cb);
    QJsonObject buildContext(bool unauthenticated = false) const;

    friend class TestLyricsParser;

    AuthManager *m_auth = nullptr;
    QNetworkAccessManager *m_nam = nullptr;
};

} // namespace KytMusic
