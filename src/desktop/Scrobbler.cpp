#include "Scrobbler.h"

#include "auth/AuthManager.h"
#include "kytmusic.h"
#include "player/PlaybackController.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTime>
#include <QUrl>
#include <QUrlQuery>
#include <qt6keychain/keychain.h>

namespace KytMusic {

namespace {
constexpr auto kKeychainService = "org.kde.kytmusic";
constexpr auto kListenBrainzKey = "scrobble_listenbrainz_token";
constexpr auto kLastFmKey = "scrobble_lastfm_secrets";
constexpr auto kListenBrainzBaseUrl = "https://api.listenbrainz.org/1";
constexpr auto kLastFmEndpoint = "https://ws.audioscrobbler.com/2.0/";
} // namespace

Scrobbler::Scrobbler(PlaybackController *playback,
                     AuthManager *auth,
                     QObject *parent)
    : QObject(parent)
    , m_playback(playback)
    , m_auth(auth)
    , m_nam(new QNetworkAccessManager(this))
{
    m_listenBrainzStatus = QStringLiteral("Not configured");
    m_lastFmStatus = QStringLiteral("Not configured");

    if (m_playback) {
        connect(m_playback, &PlaybackController::trackNowPlayingForScrobble,
                this, &Scrobbler::onTrackNowPlaying);
        connect(m_playback, &PlaybackController::trackScrobbleQualified,
                this, &Scrobbler::onTrackScrobbleQualified);
    }
}

bool Scrobbler::isAnonymous() const
{
    return m_auth && m_auth->isAnonymousMode();
}

bool Scrobbler::isLastFmConfigured() const
{
    return !KytMusicSettings::self()->lastFmApiKey().trimmed().isEmpty()
           && !m_lastFmApiSecret.isEmpty()
           && !m_lastFmSessionKey.isEmpty();
}

QString Scrobbler::lastFmUsername() const
{
    return KytMusicSettings::self()->lastFmUsername();
}

void Scrobbler::setBusy(bool busy)
{
    if (m_busy != busy) {
        m_busy = busy;
        emit stateChanged();
    }
}

void Scrobbler::loadSecrets()
{
    auto *lbJob = new QKeychain::ReadPasswordJob(QString::fromLatin1(kKeychainService), this);
    lbJob->setKey(QString::fromLatin1(kListenBrainzKey));
    lbJob->setAutoDelete(true);
    connect(lbJob, &QKeychain::Job::finished, this, [this, lbJob]() {
        if (lbJob->error() == QKeychain::NoError && !lbJob->textData().trimmed().isEmpty()) {
            m_listenBrainzToken = lbJob->textData().trimmed();
            m_listenBrainzStatus = QStringLiteral("Token saved");
            emit stateChanged();
            if (KytMusicSettings::self()->listenBrainzEnabled()) {
                validateListenBrainzToken(m_listenBrainzToken);
            }
        } else {
            m_listenBrainzToken.clear();
            m_listenBrainzUser.clear();
            m_listenBrainzStatus = QStringLiteral("Not configured");
            emit stateChanged();
        }
    });
    lbJob->start();

    auto *lfmJob = new QKeychain::ReadPasswordJob(QString::fromLatin1(kKeychainService), this);
    lfmJob->setKey(QString::fromLatin1(kLastFmKey));
    lfmJob->setAutoDelete(true);
    connect(lfmJob, &QKeychain::Job::finished, this, [this, lfmJob]() {
        if (lfmJob->error() == QKeychain::NoError) {
            const QJsonObject obj = QJsonDocument::fromJson(lfmJob->textData().toUtf8()).object();
            m_lastFmApiSecret = obj.value(QStringLiteral("apiSecret")).toString().trimmed();
            m_lastFmSessionKey = obj.value(QStringLiteral("sessionKey")).toString().trimmed();
        } else {
            m_lastFmApiSecret.clear();
            m_lastFmSessionKey.clear();
        }
        if (isLastFmConfigured()) {
            const QString user = KytMusicSettings::self()->lastFmUsername();
            m_lastFmStatus = user.isEmpty()
                                 ? QStringLiteral("Connected")
                                 : QStringLiteral("Connected as %1").arg(user);
        } else if (!KytMusicSettings::self()->lastFmApiKey().trimmed().isEmpty() && !m_lastFmApiSecret.isEmpty()) {
            m_lastFmStatus = QStringLiteral("API keys saved (authorize account)");
        } else {
            m_lastFmStatus = QStringLiteral("Not configured");
        }
        emit stateChanged();
    });
    lfmJob->start();
}

void Scrobbler::saveListenBrainzToken(const QString &token)
{
    const QString clean = token.trimmed();
    if (clean.isEmpty()) {
        clearListenBrainzToken();
        return;
    }
    setBusy(true);
    m_listenBrainzToken = clean;
    m_listenBrainzStatus = QStringLiteral("Saving token...");
    emit stateChanged();

    auto *job = new QKeychain::WritePasswordJob(QString::fromLatin1(kKeychainService), this);
    job->setKey(QString::fromLatin1(kListenBrainzKey));
    job->setTextData(clean);
    job->setAutoDelete(true);
    connect(job, &QKeychain::Job::finished, this, [this, job, clean]() {
        if (job->error() != QKeychain::NoError) {
            m_listenBrainzStatus = QStringLiteral("Keychain error: %1").arg(job->errorString());
            setBusy(false);
            return;
        }
        validateListenBrainzToken(clean);
    });
    job->start();
}

void Scrobbler::validateListenBrainzToken(const QString &token)
{
    QNetworkRequest req(QUrl(QString::fromLatin1(kListenBrainzBaseUrl) + QStringLiteral("/validate-token")));
    req.setRawHeader("Authorization", QByteArray("Token ") + token.toUtf8());
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KytMusic/0.1.0"));

    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray raw = reply->readAll();
        const QJsonObject obj = QJsonDocument::fromJson(raw).object();
        if (reply->error() == QNetworkReply::NoError && obj.value(QStringLiteral("valid")).toBool()) {
            m_listenBrainzUser = obj.value(QStringLiteral("user_name")).toString();
            m_listenBrainzStatus = m_listenBrainzUser.isEmpty()
                                       ? QStringLiteral("Token valid")
                                       : QStringLiteral("Connected as %1").arg(m_listenBrainzUser);
        } else if (obj.contains(QStringLiteral("valid")) && !obj.value(QStringLiteral("valid")).toBool()) {
            m_listenBrainzUser.clear();
            m_listenBrainzStatus = QStringLiteral("Invalid ListenBrainz token");
        } else if (reply->error() != QNetworkReply::NoError) {
            m_listenBrainzStatus = QStringLiteral("Token saved (verify failed: %1)").arg(reply->errorString());
        } else {
            m_listenBrainzStatus = QStringLiteral("Token saved");
        }
        setBusy(false);
    });
}

void Scrobbler::clearListenBrainzToken()
{
    m_listenBrainzToken.clear();
    m_listenBrainzUser.clear();
    m_listenBrainzStatus = QStringLiteral("Not configured");
    KytMusicSettings::self()->setListenBrainzEnabled(false);
    KytMusicSettings::self()->save();

    auto *job = new QKeychain::DeletePasswordJob(QString::fromLatin1(kKeychainService), this);
    job->setKey(QString::fromLatin1(kListenBrainzKey));
    job->setAutoDelete(true);
    connect(job, &QKeychain::Job::finished, this, [this](QKeychain::Job *) {
        emit stateChanged();
    });
    job->start();
    emit stateChanged();
}

void Scrobbler::persistLastFmSecrets(const QString &apiSecret, const QString &sessionKey)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("apiSecret"), apiSecret);
    obj.insert(QStringLiteral("sessionKey"), sessionKey);

    auto *job = new QKeychain::WritePasswordJob(QString::fromLatin1(kKeychainService), this);
    job->setKey(QString::fromLatin1(kLastFmKey));
    job->setTextData(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
    job->setAutoDelete(true);
    connect(job, &QKeychain::Job::finished, this, [this, job]() {
        if (job->error() != QKeychain::NoError) {
            m_lastFmStatus = QStringLiteral("Keychain error: %1").arg(job->errorString());
        } else if (isLastFmConfigured()) {
            const QString user = KytMusicSettings::self()->lastFmUsername();
            m_lastFmStatus = user.isEmpty()
                                 ? QStringLiteral("Connected")
                                 : QStringLiteral("Connected as %1").arg(user);
        } else if (!KytMusicSettings::self()->lastFmApiKey().trimmed().isEmpty() && !m_lastFmApiSecret.isEmpty()) {
            m_lastFmStatus = QStringLiteral("API keys saved (authorize account)");
        } else {
            m_lastFmStatus = QStringLiteral("Incomplete Last.fm settings");
        }
        setBusy(false);
    });
    job->start();
}

void Scrobbler::saveLastFmCredentials(const QString &apiKey,
                                      const QString &apiSecret,
                                      const QString &sessionKey)
{
    const QString cleanKey = apiKey.trimmed();
    const QString cleanSecret = apiSecret.trimmed().isEmpty() ? m_lastFmApiSecret : apiSecret.trimmed();
    const QString cleanSession = sessionKey.trimmed().isEmpty() ? m_lastFmSessionKey : sessionKey.trimmed();

    KytMusicSettings::self()->setLastFmApiKey(cleanKey);
    KytMusicSettings::self()->save();
    m_lastFmApiSecret = cleanSecret;
    m_lastFmSessionKey = cleanSession;

    setBusy(true);
    persistLastFmSecrets(cleanSecret, cleanSession);
}

void Scrobbler::startLastFmBrowserAuth(const QString &apiKey, const QString &apiSecret)
{
    const QString cleanKey = apiKey.trimmed().isEmpty() ? KytMusicSettings::self()->lastFmApiKey().trimmed() : apiKey.trimmed();
    const QString cleanSecret = apiSecret.trimmed().isEmpty() ? m_lastFmApiSecret : apiSecret.trimmed();
    if (cleanKey.isEmpty() || cleanSecret.isEmpty()) {
        m_lastFmStatus = QStringLiteral("Enter your Last.fm API Key and API Secret first");
        emit stateChanged();
        return;
    }

    KytMusicSettings::self()->setLastFmApiKey(cleanKey);
    KytMusicSettings::self()->save();
    m_lastFmApiSecret = cleanSecret;
    m_lastFmPendingToken.clear();
    setBusy(true);

    QMap<QString, QString> params;
    params.insert(QStringLiteral("method"), QStringLiteral("auth.getToken"));
    params.insert(QStringLiteral("api_key"), cleanKey);
    params.insert(QStringLiteral("api_sig"), signLastFmParams(params, cleanSecret));
    params.insert(QStringLiteral("format"), QStringLiteral("json"));

    QUrl url(QString::fromLatin1(kLastFmEndpoint));
    QUrlQuery q;
    for (auto it = params.cbegin(); it != params.cend(); ++it) {
        q.addQueryItem(it.key(), it.value());
    }
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KytMusic/0.1.0"));
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, cleanKey, cleanSecret]() {
        reply->deleteLater();
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString token = obj.value(QStringLiteral("token")).toString().trimmed();
        if (reply->error() != QNetworkReply::NoError || token.isEmpty()) {
            const QString msg = obj.value(QStringLiteral("message")).toString();
            m_lastFmStatus = !msg.isEmpty()
                                 ? msg
                                 : QStringLiteral("Failed to request Last.fm token: %1").arg(reply->errorString());
            setBusy(false);
            return;
        }
        m_lastFmPendingToken = token;
        m_lastFmStatus = QStringLiteral("Approve KytMusic in your browser, then click Complete Authorization");
        persistLastFmSecrets(cleanSecret, m_lastFmSessionKey);

        QUrl authUrl(QStringLiteral("https://www.last.fm/api/auth/"));
        QUrlQuery aq;
        aq.addQueryItem(QStringLiteral("api_key"), cleanKey);
        aq.addQueryItem(QStringLiteral("token"), token);
        authUrl.setQuery(aq);
        QDesktopServices::openUrl(authUrl);
    });
}

void Scrobbler::completeLastFmBrowserAuth()
{
    const QString cleanKey = KytMusicSettings::self()->lastFmApiKey().trimmed();
    if (cleanKey.isEmpty() || m_lastFmApiSecret.isEmpty() || m_lastFmPendingToken.isEmpty()) {
        m_lastFmStatus = QStringLiteral("Start browser authorization first");
        emit stateChanged();
        return;
    }

    setBusy(true);
    QMap<QString, QString> params;
    params.insert(QStringLiteral("method"), QStringLiteral("auth.getSession"));
    params.insert(QStringLiteral("api_key"), cleanKey);
    params.insert(QStringLiteral("token"), m_lastFmPendingToken);

    QNetworkRequest req{QUrl(QString::fromLatin1(kLastFmEndpoint))};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KytMusic/0.1.0"));

    QNetworkReply *reply = m_nam->post(req, buildLastFmSignedFormBody(params, m_lastFmApiSecret));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QJsonObject session = obj.value(QStringLiteral("session")).toObject();
        const QString sk = session.value(QStringLiteral("key")).toString().trimmed();
        const QString name = session.value(QStringLiteral("name")).toString().trimmed();
        if (reply->error() != QNetworkReply::NoError || sk.isEmpty()) {
            const QString msg = obj.value(QStringLiteral("message")).toString();
            m_lastFmStatus = !msg.isEmpty()
                                 ? msg
                                 : QStringLiteral("Authorization failed: %1").arg(reply->errorString());
            setBusy(false);
            return;
        }
        m_lastFmPendingToken.clear();
        m_lastFmSessionKey = sk;
        KytMusicSettings::self()->setLastFmUsername(name);
        KytMusicSettings::self()->setLastFmEnabled(true);
        KytMusicSettings::self()->save();
        persistLastFmSecrets(m_lastFmApiSecret, sk);
    });
}

void Scrobbler::clearLastFmCredentials()
{
    m_lastFmApiSecret.clear();
    m_lastFmSessionKey.clear();
    m_lastFmPendingToken.clear();
    m_lastFmStatus = QStringLiteral("Not configured");
    KytMusicSettings::self()->setLastFmApiKey(QString());
    KytMusicSettings::self()->setLastFmUsername(QString());
    KytMusicSettings::self()->setLastFmEnabled(false);
    KytMusicSettings::self()->save();

    auto *job = new QKeychain::DeletePasswordJob(QString::fromLatin1(kKeychainService), this);
    job->setKey(QString::fromLatin1(kLastFmKey));
    job->setAutoDelete(true);
    connect(job, &QKeychain::Job::finished, this, [this](QKeychain::Job *) {
        emit stateChanged();
    });
    job->start();
    emit stateChanged();
}

QJsonObject Scrobbler::buildListenBrainzPayload(const TrackItem &track,
                                                bool isNowPlaying,
                                                qint64 startedAtEpoch)
{
    QJsonObject additionalInfo;
    additionalInfo.insert(QStringLiteral("media_player"), QStringLiteral("KytMusic"));
    additionalInfo.insert(QStringLiteral("submission_client"), QStringLiteral("KytMusic"));
    if (track.durationSeconds > 0) {
        additionalInfo.insert(QStringLiteral("duration_ms"), track.durationSeconds * 1000);
    }

    QJsonObject meta;
    meta.insert(QStringLiteral("artist_name"), track.artistDisplay());
    meta.insert(QStringLiteral("track_name"), track.title);
    if (!track.album.title.trimmed().isEmpty()) {
        meta.insert(QStringLiteral("release_name"), track.album.title.trimmed());
    }
    meta.insert(QStringLiteral("additional_info"), additionalInfo);

    QJsonObject item;
    item.insert(QStringLiteral("track_metadata"), meta);
    if (!isNowPlaying && startedAtEpoch > 0) {
        item.insert(QStringLiteral("listened_at"), startedAtEpoch);
    }

    QJsonObject root;
    root.insert(QStringLiteral("listen_type"),
                isNowPlaying ? QStringLiteral("playing_now") : QStringLiteral("single"));
    root.insert(QStringLiteral("payload"), QJsonArray{item});
    return root;
}

QString Scrobbler::signLastFmParams(const QMap<QString, QString> &params, const QString &apiSecret)
{
    QString raw;
    for (auto it = params.cbegin(); it != params.cend(); ++it) {
        if (it.key() == QStringLiteral("format") || it.key() == QStringLiteral("callback")) {
            continue;
        }
        raw += it.key() + it.value();
    }
    raw += apiSecret;
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Md5).toHex());
}

QByteArray Scrobbler::buildLastFmSignedFormBody(QMap<QString, QString> params, const QString &apiSecret)
{
    params.remove(QStringLiteral("format"));
    params.insert(QStringLiteral("api_sig"), signLastFmParams(params, apiSecret));
    params.insert(QStringLiteral("format"), QStringLiteral("json"));

    QUrlQuery query;
    for (auto it = params.cbegin(); it != params.cend(); ++it) {
        query.addQueryItem(it.key(), it.value());
    }
    return query.toString(QUrl::FullyEncoded).toUtf8();
}

void Scrobbler::onTrackNowPlaying(const TrackItem &track)
{
    if (isAnonymous() || !track.isValid() || track.title.trimmed().isEmpty()
        || track.artistDisplay().trimmed().isEmpty()) {
        return;
    }
    if (KytMusicSettings::self()->listenBrainzEnabled() && listenBrainzHasToken()) {
        submitListenBrainz(track, true, 0);
    }
    if (KytMusicSettings::self()->lastFmEnabled() && isLastFmConfigured()) {
        submitLastFm(track, true, 0);
    }
}

void Scrobbler::onTrackScrobbleQualified(const TrackItem &track, qint64 startedAtEpoch, int)
{
    if (isAnonymous() || !track.isValid() || track.title.trimmed().isEmpty()
        || track.artistDisplay().trimmed().isEmpty()) {
        return;
    }
    if (KytMusicSettings::self()->listenBrainzEnabled() && listenBrainzHasToken()) {
        submitListenBrainz(track, false, startedAtEpoch);
    }
    if (KytMusicSettings::self()->lastFmEnabled() && isLastFmConfigured()) {
        submitLastFm(track, false, startedAtEpoch);
    }
}

void Scrobbler::submitListenBrainz(const TrackItem &track, bool isNowPlaying, qint64 startedAtEpoch)
{
    QNetworkRequest req(QUrl(QString::fromLatin1(kListenBrainzBaseUrl) + QStringLiteral("/submit-listens")));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KytMusic/0.1.0"));
    req.setRawHeader("Authorization", QByteArray("Token ") + m_listenBrainzToken.toUtf8());

    const QJsonObject payload = buildListenBrainzPayload(track, isNowPlaying, startedAtEpoch);
    QNetworkReply *reply = m_nam->post(req, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    const QString title = track.title;
    connect(reply, &QNetworkReply::finished, this, [this, reply, isNowPlaying, title]() {
        reply->deleteLater();
        if (isNowPlaying) {
            return;
        }
        if (reply->error() == QNetworkReply::NoError) {
            m_lastScrobbleStatus = QStringLiteral("ListenBrainz scrobbled \"%1\" (%2)")
                                       .arg(title, QTime::currentTime().toString(QStringLiteral("HH:mm")));
        } else {
            m_lastScrobbleStatus = QStringLiteral("ListenBrainz error: %1").arg(reply->errorString());
        }
        emit stateChanged();
    });
}

void Scrobbler::submitLastFm(const TrackItem &track, bool isNowPlaying, qint64 startedAtEpoch)
{
    QMap<QString, QString> params;
    params.insert(QStringLiteral("method"),
                  isNowPlaying ? QStringLiteral("track.updateNowPlaying")
                               : QStringLiteral("track.scrobble"));
    params.insert(QStringLiteral("api_key"), KytMusicSettings::self()->lastFmApiKey().trimmed());
    params.insert(QStringLiteral("sk"), m_lastFmSessionKey);
    params.insert(QStringLiteral("artist"), track.artists.isEmpty() ? track.artistDisplay() : track.artists.first().name);
    params.insert(QStringLiteral("track"), track.title);
    if (!track.album.title.trimmed().isEmpty()) {
        params.insert(QStringLiteral("album"), track.album.title.trimmed());
    }
    if (track.durationSeconds > 0) {
        params.insert(QStringLiteral("duration"), QString::number(track.durationSeconds));
    }
    if (!isNowPlaying) {
        params.insert(QStringLiteral("timestamp"), QString::number(startedAtEpoch));
    }

    QNetworkRequest req{QUrl(QString::fromLatin1(kLastFmEndpoint))};
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KytMusic/0.1.0"));

    QNetworkReply *reply = m_nam->post(req, buildLastFmSignedFormBody(params, m_lastFmApiSecret));
    const QString title = track.title;
    connect(reply, &QNetworkReply::finished, this, [this, reply, isNowPlaying, title]() {
        reply->deleteLater();
        if (isNowPlaying) {
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() == QNetworkReply::NoError && !obj.contains(QStringLiteral("error"))) {
            m_lastScrobbleStatus = QStringLiteral("Last.fm scrobbled \"%1\" (%2)")
                                       .arg(title, QTime::currentTime().toString(QStringLiteral("HH:mm")));
        } else {
            const QString msg = obj.value(QStringLiteral("message")).toString();
            m_lastScrobbleStatus = QStringLiteral("Last.fm error: %1")
                                       .arg(!msg.isEmpty() ? msg : reply->errorString());
        }
        emit stateChanged();
    });
}

} // namespace KytMusic
