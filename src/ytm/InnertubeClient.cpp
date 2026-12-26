#include "InnertubeClient.h"

#include "InnertubeParser.h"
#include "LyricsParser.h"
#include "auth/AuthManager.h"
#include "kytmusic.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkCookie>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRandomGenerator>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>
#include <memory>

namespace KytMusic {

namespace {
constexpr auto kOrigin = "https://music.youtube.com";
constexpr auto kUserAgent = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";
constexpr auto kFallbackClientVersion = "1.20261213.16.00";
constexpr auto kLrcLibUserAgent = "KytMusic/0.1.0 (KDE Plasma)";

struct LrcLibLookupState {
    TrackItem track;
    QString rawArtist;
    QString cleanTitle;
    QString cleanArtist;
    QString rankArtist;
    QString cleanAlbum;
    QUrl exactUrl;
    bool searchAlreadyBroadQ = false;
    bool collectAll = false;
    LyricsData fallbackLyrics;
    QJsonArray collectedObjects;
    QSet<qint64> seenIds;
    InnertubeClient::LyricsCallback cb;
};

void appendUniqueLrcLibObject(LrcLibLookupState &state, const QJsonObject &obj)
{
    if (obj.isEmpty() || obj.value(QStringLiteral("instrumental")).toBool()) {
        return;
    }
    const qint64 id = static_cast<qint64>(obj.value(QStringLiteral("id")).toDouble(0.0));
    if (id > 0) {
        if (state.seenIds.contains(id)) {
            return;
        }
        state.seenIds.insert(id);
    }
    state.collectedObjects.append(obj);
}

void finishLrcLibLookup(const std::shared_ptr<LrcLibLookupState> &state)
{
    if (!state || !state->cb) {
        return;
    }

    const QList<LyricsCandidate> ranked = LyricsParser::rankLrcLibResults(
        state->collectedObjects, state->cleanTitle, state->rankArtist, state->track.durationSeconds);

    LyricsLookupResult result;
    const LyricsCandidate *bestAuto = nullptr;
    for (const auto &c : ranked) {
        if (c.artistMatched && c.score > 0) {
            bestAuto = &c;
            break;
        }
    }
    const bool hasStrongMatch = (bestAuto != nullptr);
    const bool hasGoodSynced = hasStrongMatch && bestAuto->synced;

    QList<LyricsCandidate> candidates;
    for (const auto &c : ranked) {
        if (state->collectAll) {
            if (candidates.size() < 15) {
                candidates.append(c);
            }
        } else if ((c.artistMatched && c.score > -200) || (!c.artistMatched && c.score > -450)) {
            candidates.append(c);
        }
    }

    if (hasGoodSynced) {
        result.selected = bestAuto->data;
    } else if (!state->fallbackLyrics.lines.isEmpty()) {
        result.selected = state->fallbackLyrics;
    } else if (hasStrongMatch) {
        result.selected = bestAuto->data;
    }

    if (!state->fallbackLyrics.lines.isEmpty()) {
        LyricsCandidate ytmCand;
        ytmCand.id = -1;
        ytmCand.trackName = state->track.title;
        ytmCand.artistName = state->track.artistDisplay();
        ytmCand.albumName = state->track.album.title;
        ytmCand.durationSeconds = state->track.durationSeconds;
        ytmCand.synced = state->fallbackLyrics.synced;
        ytmCand.source = state->fallbackLyrics.source.isEmpty()
                             ? QStringLiteral("YouTube Music")
                             : state->fallbackLyrics.source;
        ytmCand.score = 1000;
        ytmCand.data = state->fallbackLyrics;

        if (hasGoodSynced) {
            candidates.append(ytmCand);
        } else {
            candidates.prepend(ytmCand);
        }
    }

    result.candidates = std::move(candidates);
    if (!result.selected.lines.isEmpty()) {
        state->cb(result, QString());
    } else {
        state->cb(result, QStringLiteral("No lyrics found."));
    }
}

QUrl buildUrlForLrcLibStep(const LrcLibLookupState &state, int step)
{
    if (step == 1) {
        return state.exactUrl;
    }
    if (step == 2) {
        QUrl url(QStringLiteral("https://lrclib.net/api/get"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("track_name"), state.cleanTitle);
        if (!state.cleanArtist.isEmpty()) {
            q.addQueryItem(QStringLiteral("artist_name"), state.cleanArtist);
        } else if (!state.cleanAlbum.isEmpty()) {
            q.addQueryItem(QStringLiteral("album_name"), state.cleanAlbum);
        }
        url.setQuery(q);
        return url;
    }
    if (step == 3) {
        QUrl url(QStringLiteral("https://lrclib.net/api/search"));
        QUrlQuery q;
        if (!state.cleanArtist.isEmpty()) {
            q.addQueryItem(QStringLiteral("track_name"), state.cleanTitle);
            q.addQueryItem(QStringLiteral("artist_name"), state.cleanArtist);
        } else if (!state.cleanAlbum.isEmpty()) {
            q.addQueryItem(QStringLiteral("track_name"), state.cleanTitle);
            q.addQueryItem(QStringLiteral("album_name"), state.cleanAlbum);
        } else {
            q.addQueryItem(QStringLiteral("q"), state.cleanTitle);
        }
        url.setQuery(q);
        return url;
    }
    if (step == 4 && !state.searchAlreadyBroadQ) {
        const QString qualifier = !state.cleanArtist.isEmpty() ? state.cleanArtist : state.cleanAlbum;
        if (qualifier.isEmpty()) {
            return QUrl();
        }
        QUrl url(QStringLiteral("https://lrclib.net/api/search"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("q"), state.cleanTitle + QLatin1Char(' ') + qualifier);
        url.setQuery(q);
        return url;
    }
    if (step == 5 && !state.searchAlreadyBroadQ && !state.cleanTitle.isEmpty()) {
        QUrl url(QStringLiteral("https://lrclib.net/api/search"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("q"), state.cleanTitle);
        url.setQuery(q);
        return url;
    }
    return QUrl();
}
} // namespace

InnertubeClient::InnertubeClient(AuthManager *auth, QObject *parent)
    : QObject(parent)
    , m_auth(auth)
    , m_nam(new QNetworkAccessManager(this))
{
}

QString InnertubeClient::generateCpn()
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    QString cpn;
    cpn.reserve(16);
    for (int i = 0; i < 16; ++i) {
        const quint32 idx = QRandomGenerator::global()->bounded(static_cast<quint32>(sizeof(alphabet) - 1));
        cpn.append(QLatin1Char(alphabet[idx]));
    }
    return cpn;
}

int InnertubeClient::responseLoggedInState(const QJsonObject &root)
{
    const QJsonArray tracking = root.value(QStringLiteral("responseContext"))
                                    .toObject()
                                    .value(QStringLiteral("serviceTrackingParams"))
                                    .toArray();
    for (const auto &svcVal : tracking) {
        const QJsonArray params = svcVal.toObject().value(QStringLiteral("params")).toArray();
        for (const auto &pVal : params) {
            const QJsonObject p = pVal.toObject();
            if (p.value(QStringLiteral("key")).toString() == QStringLiteral("logged_in")) {
                const QString val = p.value(QStringLiteral("value")).toString().trimmed().toLower();
                if (val == QStringLiteral("1") || val == QStringLiteral("true")) {
                    return 1;
                }
                if (val == QStringLiteral("0") || val == QStringLiteral("false")) {
                    return 0;
                }
            }
        }
    }
    return -1;
}

QString InnertubeClient::songsSearchParams()
{
    return QStringLiteral("EgWKAQIIAWoMEAMQBBAJEAoQBRAV");
}

QJsonObject InnertubeClient::buildContext(bool unauthenticated) const
{
    QString lang = QStringLiteral("en");
    QString region = QStringLiteral("US");
    if (!unauthenticated) {
        const QLocale loc;
        const QString bcpLang = loc.bcp47Name().section(QLatin1Char('-'), 0, 0);
        if (!bcpLang.isEmpty()) {
            lang = bcpLang;
        }
        const QStringList parts = loc.name().split(QLatin1Char('_'));
        if (parts.size() >= 2 && parts.at(1).size() == 2) {
            region = parts.at(1).toUpper();
        }
    }

    const QString activeClientVersion = (!unauthenticated && m_auth && !m_auth->clientVersion().isEmpty())
                                            ? m_auth->clientVersion()
                                            : QString::fromLatin1(kFallbackClientVersion);

    QJsonObject client{
        {QStringLiteral("clientName"), QStringLiteral("WEB_REMIX")},
        {QStringLiteral("clientVersion"), activeClientVersion},
        {QStringLiteral("hl"), lang},
        {QStringLiteral("gl"), region},
    };
    if (!unauthenticated && m_auth && !m_auth->visitorData().isEmpty()) {
        client.insert(QStringLiteral("visitorData"), m_auth->visitorData());
    }

    QJsonObject context{
        {QStringLiteral("client"), client},
    };

    if (!unauthenticated && m_auth && !m_auth->activePageId().isEmpty()) {
        context.insert(QStringLiteral("user"), QJsonObject{
                                                   {QStringLiteral("onBehalfOfUser"), m_auth->activePageId()},
                                               });
    }
    return context;
}

void InnertubeClient::postInnertube(const QString &endpoint,
                                    const QJsonObject &body,
                                    const QString &continuation,
                                    JsonCallback cb,
                                    bool unauthenticated)
{
    QUrl url(QStringLiteral("https://music.youtube.com/youtubei/v1/%1").arg(endpoint));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("prettyPrint"), QStringLiteral("false"));
    if (!continuation.isEmpty()) {
        query.addQueryItem(QStringLiteral("continuation"), continuation);
        query.addQueryItem(QStringLiteral("type"), QStringLiteral("next"));
    }
    url.setQuery(query);

    const QString activeClientVersion = (!unauthenticated && m_auth && !m_auth->clientVersion().isEmpty())
                                            ? m_auth->clientVersion()
                                            : QString::fromLatin1(kFallbackClientVersion);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setRawHeader("Origin", kOrigin);
    req.setRawHeader("X-Origin", kOrigin);
    req.setRawHeader("Referer", "https://music.youtube.com/");
    req.setRawHeader("X-YouTube-Client-Name", "67");
    req.setRawHeader("X-YouTube-Client-Version", activeClientVersion.toUtf8());

    const bool sentSignedIn = (!unauthenticated && m_auth && m_auth->isSignedIn());
    if (sentSignedIn) {
        const QString authHeader = m_auth->authorizationHeader(QString::fromLatin1(kOrigin));
        if (!authHeader.isEmpty()) {
            req.setRawHeader("Authorization", authHeader.toUtf8());
        }
        req.setRawHeader("Cookie", m_auth->cookieHeader().toUtf8());
        req.setRawHeader("X-Goog-AuthUser", m_auth->activeAuthUser().toUtf8());
        req.setRawHeader("X-Youtube-Bootstrap-Logged-In", "true");
        if (!m_auth->visitorData().isEmpty()) {
            req.setRawHeader("X-Goog-Visitor-Id", m_auth->visitorData().toUtf8());
        }
        if (!m_auth->activePageId().isEmpty()) {
            req.setRawHeader("X-Goog-PageId", m_auth->activePageId().toUtf8());
        }
    }

    QJsonObject payload = body;
    payload.insert(QStringLiteral("context"), buildContext(unauthenticated));

    QNetworkReply *reply = m_nam->post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply, sentSignedIn, cb = std::move(cb)]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            cb(QJsonObject(), QStringLiteral("HTTP %1: %2").arg(status).arg(reply->errorString()));
            return;
        }
        if (sentSignedIn && m_auth) {
            const QVariant setCookieVar = reply->header(QNetworkRequest::SetCookieHeader);
            if (setCookieVar.isValid()) {
                m_auth->mergeResponseCookies(qvariant_cast<QList<QNetworkCookie>>(setCookieVar));
            }
        }
        const QByteArray raw = reply->readAll();
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            cb(QJsonObject(), QStringLiteral("Invalid JSON response: %1").arg(err.errorString()));
            return;
        }
        const QJsonObject obj = doc.object();
        if (obj.contains(QStringLiteral("error"))) {
            const QString msg = obj.value(QStringLiteral("error"))
                                    .toObject()
                                    .value(QStringLiteral("message"))
                                    .toString()
                                    .trimmed();
            cb(QJsonObject(), msg.isEmpty() ? QStringLiteral("YouTube Music API error") : msg);
            return;
        }
        if (sentSignedIn && m_auth && responseLoggedInState(obj) == 0) {
            m_auth->notifyServerLoggedOut();
        }
        cb(obj, QString());
    });
}

void InnertubeClient::fetchHome(const QString &params, const QString &continuation, HomeCallback cb)
{
    QJsonObject body;
    if (continuation.isEmpty()) {
        body.insert(QStringLiteral("browseId"), QStringLiteral("FEmusic_home"));
        if (!params.isEmpty()) {
            body.insert(QStringLiteral("params"), params);
        }
    }
    postInnertube(QStringLiteral("browse"), body, continuation, [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
        if (!err.isEmpty()) {
            cb(HomePageData{}, err);
            return;
        }
        cb(InnertubeParser::parseHome(root), QString());
    });
}

void InnertubeClient::fetchSearchSuggestions(const QString &queryText, SuggestionsCallback cb)
{
    const QJsonObject body{{QStringLiteral("input"), queryText}};
    postInnertube(QStringLiteral("music/get_search_suggestions"), body, QString(),
                  [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
                      if (!err.isEmpty()) {
                          cb({}, err);
                          return;
                      }
                      cb(InnertubeParser::parseSearchSuggestions(root), QString());
                  });
}

void InnertubeClient::search(const QString &queryText,
                             const QString &params,
                             const QString &continuation,
                             SearchCallback cb)
{
    QJsonObject body;
    if (continuation.isEmpty()) {
        body.insert(QStringLiteral("query"), queryText);
        if (!params.isEmpty()) {
            body.insert(QStringLiteral("params"), params);
        }
    }
    postInnertube(QStringLiteral("search"), body, continuation, [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
        if (!err.isEmpty()) {
            cb(SearchResultsData{}, err);
            return;
        }
        cb(InnertubeParser::parseSearch(root), QString());
    });
}

void InnertubeClient::searchTrackVersions(const QString &queryText,
                                          const QString &params,
                                          TrackListCallback cb)
{
    QJsonObject body;
    body.insert(QStringLiteral("query"), queryText);
    if (!params.isEmpty()) {
        body.insert(QStringLiteral("params"), params);
    }
    postInnertube(QStringLiteral("search"), body, QString(), [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
        if (!err.isEmpty()) {
            cb({}, err);
            return;
        }
        cb(InnertubeParser::parseSearchAllTracks(root), QString());
    });
}

void InnertubeClient::searchTracksUnauthenticated(const QString &queryText,
                                                  const QString &params,
                                                  TrackListCallback cb)
{
    QJsonObject body;
    body.insert(QStringLiteral("query"), queryText);
    if (!params.isEmpty()) {
        body.insert(QStringLiteral("params"), params);
    }
    postInnertube(QStringLiteral("search"),
                  body,
                  QString(),
                  [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
                      if (!err.isEmpty()) {
                          cb({}, err);
                          return;
                      }
                      cb(InnertubeParser::parseSearchAllTracks(root), QString());
                  },
                  /*unauthenticated=*/true);
}

void InnertubeClient::fetchBrowse(const QString &browseId,
                                  const QString &params,
                                  const QString &continuation,
                                  BrowseCallback cb)
{
    QJsonObject body;
    if (continuation.isEmpty()) {
        body.insert(QStringLiteral("browseId"), browseId);
        if (!params.isEmpty()) {
            body.insert(QStringLiteral("params"), params);
        }
    }
    postInnertube(QStringLiteral("browse"), body, continuation,
                  [browseId, cb = std::move(cb)](const QJsonObject &root, const QString &err) {
                      if (!err.isEmpty()) {
                          cb(BrowseDetailData{}, err);
                          return;
                      }
                      cb(InnertubeParser::parseBrowseDetail(root, browseId), QString());
                  });
}

void InnertubeClient::fetchNext(const QString &videoId,
                                const QString &playlistId,
                                const QString &params,
                                const QString &continuation,
                                NextCallback cb)
{
    QJsonObject body;
    if (continuation.isEmpty()) {
        if (!videoId.isEmpty()) {
            body.insert(QStringLiteral("videoId"), videoId);
        }
        if (!playlistId.isEmpty()) {
            body.insert(QStringLiteral("playlistId"), playlistId);
        }
        if (!params.isEmpty()) {
            body.insert(QStringLiteral("params"), params);
        }
        body.insert(QStringLiteral("isAudioOnly"), true);
        body.insert(QStringLiteral("enablePersistentPlaylistPanel"), true);
    }
    postInnertube(QStringLiteral("next"), body, continuation, [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
        if (!err.isEmpty()) {
            cb(NextQueueData{}, err);
            return;
        }
        cb(InnertubeParser::parseNext(root), QString());
    });
}

void InnertubeClient::fetchTrackMetadataBatch(const QStringList &videoIds, TrackListCallback cb)
{
    QJsonArray idsArr;
    QSet<QString> seen;
    for (const QString &raw : videoIds) {
        const QString id = raw.trimmed();
        if (id.isEmpty() || seen.contains(id)) {
            continue;
        }
        seen.insert(id);
        idsArr.append(id);
        if (idsArr.size() >= 25) {
            break;
        }
    }
    if (idsArr.isEmpty()) {
        cb({}, QString());
        return;
    }

    const QJsonObject body{{QStringLiteral("videoIds"), idsArr}};
    postInnertube(QStringLiteral("music/get_queue"), body, QString(),
                  [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
                      if (!err.isEmpty()) {
                          cb({}, err);
                          return;
                      }
                      cb(InnertubeParser::parseQueueMetadata(root), QString());
                  });
}

void InnertubeClient::fetchLyrics(const TrackItem &track, const QString &lyricsBrowseId, LyricsCallback cb)
{
    const bool useLrcLib = KytMusicSettings::self()->lrcLibFallback();
    if (lyricsBrowseId.isEmpty()) {
        if (useLrcLib) {
            fetchLrcLib(track, LyricsData{}, false, std::move(cb));
        } else {
            cb(LyricsLookupResult{}, QStringLiteral("Lyrics unavailable for this track."));
        }
        return;
    }

    QPointer<InnertubeClient> self(this);
    const QJsonObject body{{QStringLiteral("browseId"), lyricsBrowseId}};
    postInnertube(QStringLiteral("browse"), body, QString(),
                  [self, track, useLrcLib, cb = std::move(cb)](const QJsonObject &root, const QString &err) mutable {
                      LyricsData ytmLyrics;
                      if (err.isEmpty()) {
                          ytmLyrics = InnertubeParser::parseLyrics(root);
                      }
                      if (ytmLyrics.synced && !ytmLyrics.lines.isEmpty()) {
                          LyricsLookupResult res;
                          res.selected = ytmLyrics;
                          LyricsCandidate cand;
                          cand.id = -1;
                          cand.trackName = track.title;
                          cand.artistName = track.artistDisplay();
                          cand.albumName = track.album.title;
                          cand.durationSeconds = track.durationSeconds;
                          cand.synced = true;
                          cand.source = ytmLyrics.source;
                          cand.data = ytmLyrics;
                          res.candidates.append(cand);
                          cb(res, QString());
                          return;
                      }
                      if (useLrcLib && self) {
                          self->fetchLrcLib(track, std::move(ytmLyrics), false, std::move(cb));
                          return;
                      }
                      if (!ytmLyrics.lines.isEmpty()) {
                          LyricsLookupResult res;
                          res.selected = ytmLyrics;
                          LyricsCandidate cand;
                          cand.id = -1;
                          cand.trackName = track.title;
                          cand.artistName = track.artistDisplay();
                          cand.albumName = track.album.title;
                          cand.durationSeconds = track.durationSeconds;
                          cand.synced = false;
                          cand.source = ytmLyrics.source;
                          cand.data = ytmLyrics;
                          res.candidates.append(cand);
                          cb(res, QString());
                      } else {
                          cb(LyricsLookupResult{}, err.isEmpty() ? QStringLiteral("No lyrics available.") : err);
                      }
                  });
}

void InnertubeClient::fetchCredits(const QString &creditsBrowseId, CreditsCallback cb)
{
    if (creditsBrowseId.isEmpty()) {
        cb(CreditsData{}, QStringLiteral("No credits endpoint."));
        return;
    }
    const QJsonObject body{{QStringLiteral("browseId"), creditsBrowseId}};
    postInnertube(QStringLiteral("browse"), body, QString(),
                  [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
                      if (!err.isEmpty()) {
                          cb(CreditsData{}, err);
                          return;
                      }
                      cb(InnertubeParser::parseCredits(root), QString());
                  });
}

void InnertubeClient::fetchLrcLib(const TrackItem &track,
                                  LyricsData fallbackLyrics,
                                  bool collectAll,
                                  LyricsCallback cb)
{
    if (track.title.trimmed().isEmpty()) {
        auto emptyState = std::make_shared<LrcLibLookupState>();
        emptyState->track = track;
        emptyState->fallbackLyrics = std::move(fallbackLyrics);
        emptyState->collectAll = collectAll;
        emptyState->cb = std::move(cb);
        finishLrcLibLookup(emptyState);
        return;
    }

    auto state = std::make_shared<LrcLibLookupState>();
    state->track = track;
    state->fallbackLyrics = std::move(fallbackLyrics);
    state->collectAll = collectAll;
    state->cb = std::move(cb);

    QString rawTitle = track.title.trimmed();
    QString rawArtist = !track.artists.isEmpty() ? track.artists.first().name.trimmed() : QString();
    if (rawArtist.isEmpty()) {
        const int dashIdx = rawTitle.indexOf(QStringLiteral(" - "));
        if (dashIdx > 0 && dashIdx + 3 < rawTitle.size()) {
            rawArtist = rawTitle.left(dashIdx).trimmed();
            rawTitle = rawTitle.mid(dashIdx + 3).trimmed();
        }
    }

    state->rawArtist = rawArtist;
    state->cleanTitle = LyricsParser::normalizeTrackTitle(rawTitle);
    state->cleanArtist = LyricsParser::normalizeArtistName(rawArtist);
    state->rankArtist = (track.artists.size() > 1) ? track.artistDisplay() : state->cleanArtist;
    state->cleanAlbum = LyricsParser::normalizeTrackTitle(track.album.title);
    state->searchAlreadyBroadQ = state->cleanArtist.isEmpty() && state->cleanAlbum.isEmpty();

    QUrl exactUrl(QStringLiteral("https://lrclib.net/api/get"));
    QUrlQuery exactQuery;
    exactQuery.addQueryItem(QStringLiteral("track_name"),
                            state->cleanTitle.isEmpty() ? rawTitle : state->cleanTitle);
    const QString cleanOrRawArtist = !state->cleanArtist.isEmpty() ? state->cleanArtist : rawArtist;
    if (!cleanOrRawArtist.isEmpty()) {
        exactQuery.addQueryItem(QStringLiteral("artist_name"), cleanOrRawArtist);
    }
    const QString cleanOrRawAlbum = !state->cleanAlbum.isEmpty() ? state->cleanAlbum : track.album.title;
    if (!cleanOrRawAlbum.isEmpty()) {
        exactQuery.addQueryItem(QStringLiteral("album_name"), cleanOrRawAlbum);
    }
    if (track.durationSeconds > 0) {
        exactQuery.addQueryItem(QStringLiteral("duration"), QString::number(track.durationSeconds));
    }
    exactUrl.setQuery(exactQuery);
    state->exactUrl = exactUrl;

    auto runStep = std::make_shared<std::function<void(int)>>();
    QPointer<InnertubeClient> self(this);

    *runStep = [self, state, runStep](int step) {
        if (!self || !self->m_nam) {
            return;
        }
        if (step > 5) {
            finishLrcLibLookup(state);
            return;
        }

        const QUrl url = buildUrlForLrcLibStep(*state, step);
        if (!url.isValid() || (step == 2 && url == state->exactUrl)) {
            (*runStep)(step + 1);
            return;
        }

        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kLrcLibUserAgent));

        QNetworkReply *reply = self->m_nam->get(req);
        connect(reply, &QNetworkReply::finished, self.data(), [self, reply, state, step, runStep]() {
            reply->deleteLater();
            if (!self) {
                return;
            }

            if (reply->error() == QNetworkReply::NoError) {
                const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
                if (step <= 2 && doc.isObject()) {
                    appendUniqueLrcLibObject(*state, doc.object());
                } else if (step >= 3 && doc.isArray()) {
                    const QJsonArray arr = doc.array();
                    for (const auto &val : arr) {
                        if (val.isObject()) {
                            appendUniqueLrcLibObject(*state, val.toObject());
                        }
                    }
                }

                const QList<LyricsCandidate> ranked = LyricsParser::rankLrcLibResults(
                    state->collectedObjects, state->cleanTitle, state->rankArtist, state->track.durationSeconds);

                if (step <= 2) {
                    // Only stop early on exact /api/get when score confirms full synced match and caller didn't request alternatives.
                    if (!state->collectAll && !ranked.isEmpty()
                        && ranked.first().artistMatched && ranked.first().synced && ranked.first().score >= 720) {
                        finishLrcLibLookup(state);
                        return;
                    }
                } else {
                    if (state->collectAll && !ranked.isEmpty()) {
                        finishLrcLibLookup(state);
                        return;
                    }
                    if (!ranked.isEmpty() && ranked.first().artistMatched
                        && ranked.first().synced && ranked.first().score > 0) {
                        finishLrcLibLookup(state);
                        return;
                    }
                }
            }

            (*runStep)(step + 1);
        });
    };

    (*runStep)(collectAll ? 3 : 1);
}

void InnertubeClient::searchLyricsManual(const QString &title,
                                         const QString &artist,
                                         int durationSeconds,
                                         const LyricsData &fallbackLyrics,
                                         bool collectAll,
                                         LyricsCallback cb)
{
    TrackItem queryTrack;
    queryTrack.title = title.trimmed();
    if (!artist.trimmed().isEmpty()) {
        queryTrack.artists.append(ArtistRef{artist.trimmed(), QString()});
    }
    queryTrack.durationSeconds = durationSeconds;
    fetchLrcLib(queryTrack, fallbackLyrics, collectAll, std::move(cb));
}

void InnertubeClient::rateTrack(const QString &videoId, const QString &rating, MutationCallback cb)
{
    QString endpoint = QStringLiteral("like/removelike");
    if (rating == QStringLiteral("LIKE")) {
        endpoint = QStringLiteral("like/like");
    } else if (rating == QStringLiteral("DISLIKE")) {
        endpoint = QStringLiteral("like/dislike");
    }
    const QJsonObject body{
        {QStringLiteral("target"), QJsonObject{{QStringLiteral("videoId"), videoId}}},
    };
    postInnertube(endpoint, body, QString(), [videoId, cb = std::move(cb)](const QJsonObject &, const QString &err) {
        cb(err.isEmpty(), videoId, err);
    });
}

void InnertubeClient::ratePlaylist(const QString &playlistId, bool save, MutationCallback cb)
{
    const QString endpoint = save ? QStringLiteral("like/like") : QStringLiteral("like/removelike");
    const QJsonObject body{
        {QStringLiteral("target"), QJsonObject{{QStringLiteral("playlistId"), playlistId}}},
    };
    postInnertube(endpoint, body, QString(), [playlistId, cb = std::move(cb)](const QJsonObject &, const QString &err) {
        cb(err.isEmpty(), playlistId, err);
    });
}

void InnertubeClient::setArtistSubscribed(const QString &channelId, bool subscribe, MutationCallback cb)
{
    const QString endpoint = subscribe ? QStringLiteral("subscription/subscribe") : QStringLiteral("subscription/unsubscribe");
    const QJsonObject body{
        {QStringLiteral("channelIds"), QJsonArray{channelId}},
    };
    postInnertube(endpoint, body, QString(), [channelId, cb = std::move(cb)](const QJsonObject &, const QString &err) {
        cb(err.isEmpty(), channelId, err);
    });
}

void InnertubeClient::createPlaylist(const QString &title,
                                     const QString &description,
                                     const QString &privacyStatus,
                                     const QStringList &videoIds,
                                     MutationCallback cb)
{
    QJsonObject body{
        {QStringLiteral("title"), title},
        {QStringLiteral("description"), description},
        {QStringLiteral("privacyStatus"), privacyStatus.isEmpty() ? QStringLiteral("PRIVATE") : privacyStatus},
    };
    if (!videoIds.isEmpty()) {
        body.insert(QStringLiteral("videoIds"), QJsonArray::fromStringList(videoIds));
    }
    postInnertube(QStringLiteral("playlist/create"), body, QString(),
                  [cb = std::move(cb)](const QJsonObject &root, const QString &err) {
                      if (!err.isEmpty()) {
                          cb(false, QString(), err);
                          return;
                      }
                      const QString playlistId = root.value(QStringLiteral("playlistId")).toString();
                      cb(!playlistId.isEmpty(), playlistId, playlistId.isEmpty() ? QStringLiteral("Failed to create playlist.") : QString());
                  });
}

void InnertubeClient::deletePlaylist(const QString &playlistId, MutationCallback cb)
{
    const QJsonObject body{{QStringLiteral("playlistId"), playlistId}};
    postInnertube(QStringLiteral("playlist/delete"), body, QString(),
                  [playlistId, cb = std::move(cb)](const QJsonObject &, const QString &err) {
                      cb(err.isEmpty(), playlistId, err);
                  });
}

void InnertubeClient::renamePlaylist(const QString &playlistId, const QString &newTitle, MutationCallback cb)
{
    const QJsonObject body{
        {QStringLiteral("playlistId"), playlistId},
        {QStringLiteral("actions"), QJsonArray{QJsonObject{
                                        {QStringLiteral("action"), QStringLiteral("ACTION_SET_PLAYLIST_NAME")},
                                        {QStringLiteral("playlistName"), newTitle},
                                    }}},
    };
    postInnertube(QStringLiteral("browse/edit_playlist"), body, QString(),
                  [playlistId, cb = std::move(cb)](const QJsonObject &, const QString &err) {
                      cb(err.isEmpty(), playlistId, err);
                  });
}

void InnertubeClient::addPlaylistItems(const QString &playlistId, const QStringList &videoIds, MutationCallback cb)
{
    QJsonArray actions;
    for (const QString &vid : videoIds) {
        actions.append(QJsonObject{
            {QStringLiteral("action"), QStringLiteral("ACTION_ADD_VIDEO")},
            {QStringLiteral("addedVideoId"), vid},
        });
    }
    const QJsonObject body{
        {QStringLiteral("playlistId"), playlistId},
        {QStringLiteral("actions"), actions},
    };
    postInnertube(QStringLiteral("browse/edit_playlist"), body, QString(),
                  [playlistId, cb = std::move(cb)](const QJsonObject &, const QString &err) {
                      cb(err.isEmpty(), playlistId, err);
                  });
}

void InnertubeClient::removePlaylistItem(const QString &playlistId,
                                         const QString &videoId,
                                         const QString &setVideoId,
                                         MutationCallback cb)
{
    const QJsonObject body{
        {QStringLiteral("playlistId"), playlistId},
        {QStringLiteral("actions"), QJsonArray{QJsonObject{
                                        {QStringLiteral("action"), QStringLiteral("ACTION_REMOVE_VIDEO")},
                                        {QStringLiteral("removedVideoId"), videoId},
                                        {QStringLiteral("setVideoId"), setVideoId},
                                    }}},
    };
    postInnertube(QStringLiteral("browse/edit_playlist"), body, QString(),
                  [playlistId, cb = std::move(cb)](const QJsonObject &, const QString &err) {
                      cb(err.isEmpty(), playlistId, err);
                  });
}

void InnertubeClient::movePlaylistItem(const QString &playlistId,
                                       const QString &setVideoId,
                                       const QString &successorSetVideoId,
                                       MutationCallback cb)
{
    QJsonObject action{
        {QStringLiteral("action"), QStringLiteral("ACTION_MOVE_VIDEO_BEFORE")},
        {QStringLiteral("setVideoId"), setVideoId},
    };
    if (!successorSetVideoId.isEmpty()) {
        action.insert(QStringLiteral("movedSetVideoIdSuccessor"), successorSetVideoId);
    }
    const QJsonObject body{
        {QStringLiteral("playlistId"), playlistId},
        {QStringLiteral("actions"), QJsonArray{action}},
    };
    postInnertube(QStringLiteral("browse/edit_playlist"), body, QString(),
                  [playlistId, cb = std::move(cb)](const QJsonObject &, const QString &err) {
                      cb(err.isEmpty(), playlistId, err);
                  });
}

void InnertubeClient::reportPlaybackStart(const QString &videoId, const QString &cpn)
{
    if (!m_auth || !m_auth->isSignedIn() || videoId.isEmpty()) {
        return;
    }
    const QString activeClientVersion = (m_auth && !m_auth->clientVersion().isEmpty())
                                            ? m_auth->clientVersion()
                                            : QString::fromLatin1(kFallbackClientVersion);
    QUrl url(QStringLiteral("https://music.youtube.com/api/stats/playback"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("ver"), QStringLiteral("2"));
    q.addQueryItem(QStringLiteral("c"), QStringLiteral("WEB_REMIX"));
    q.addQueryItem(QStringLiteral("cver"), activeClientVersion);
    q.addQueryItem(QStringLiteral("docid"), videoId);
    q.addQueryItem(QStringLiteral("cpn"), cpn);
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setRawHeader("Origin", kOrigin);
    req.setRawHeader("Cookie", m_auth->cookieHeader().toUtf8());
    req.setRawHeader("Authorization", m_auth->authorizationHeader(QString::fromLatin1(kOrigin)).toUtf8());
    req.setRawHeader("X-Goog-AuthUser", m_auth->activeAuthUser().toUtf8());

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

void InnertubeClient::reportWatchtime(const QString &videoId, const QString &cpn, double positionSeconds)
{
    if (!m_auth || !m_auth->isSignedIn() || videoId.isEmpty()) {
        return;
    }
    const QString activeClientVersion = (m_auth && !m_auth->clientVersion().isEmpty())
                                            ? m_auth->clientVersion()
                                            : QString::fromLatin1(kFallbackClientVersion);
    const QString posStr = QString::number(positionSeconds, 'f', 1);
    QUrl url(QStringLiteral("https://music.youtube.com/api/stats/watchtime"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("ver"), QStringLiteral("2"));
    q.addQueryItem(QStringLiteral("c"), QStringLiteral("WEB_REMIX"));
    q.addQueryItem(QStringLiteral("cver"), activeClientVersion);
    q.addQueryItem(QStringLiteral("docid"), videoId);
    q.addQueryItem(QStringLiteral("cpn"), cpn);
    q.addQueryItem(QStringLiteral("st"), posStr);
    q.addQueryItem(QStringLiteral("et"), posStr);
    q.addQueryItem(QStringLiteral("cmt"), posStr);
    q.addQueryItem(QStringLiteral("state"), QStringLiteral("playing"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kUserAgent));
    req.setRawHeader("Origin", kOrigin);
    req.setRawHeader("Cookie", m_auth->cookieHeader().toUtf8());
    req.setRawHeader("Authorization", m_auth->authorizationHeader(QString::fromLatin1(kOrigin)).toUtf8());
    req.setRawHeader("X-Goog-AuthUser", m_auth->activeAuthUser().toUtf8());

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

} // namespace KytMusic
