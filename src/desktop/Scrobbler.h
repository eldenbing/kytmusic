#pragma once

#include "ytm/YtmTypes.h"

#include <QByteArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QString>

class QNetworkAccessManager;

namespace KytMusic {

class AuthManager;
class PlaybackController;

class Scrobbler : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool listenBrainzHasToken READ listenBrainzHasToken NOTIFY stateChanged)
    Q_PROPERTY(QString listenBrainzUser READ listenBrainzUser NOTIFY stateChanged)
    Q_PROPERTY(QString listenBrainzStatus READ listenBrainzStatus NOTIFY stateChanged)
    Q_PROPERTY(bool lastFmConfigured READ isLastFmConfigured NOTIFY stateChanged)
    Q_PROPERTY(bool lastFmHasSecret READ lastFmHasSecret NOTIFY stateChanged)
    Q_PROPERTY(bool lastFmHasSession READ lastFmHasSession NOTIFY stateChanged)
    Q_PROPERTY(bool lastFmPendingAuth READ lastFmPendingAuth NOTIFY stateChanged)
    Q_PROPERTY(QString lastFmUsername READ lastFmUsername NOTIFY stateChanged)
    Q_PROPERTY(QString lastFmStatus READ lastFmStatus NOTIFY stateChanged)
    Q_PROPERTY(QString lastScrobbleStatus READ lastScrobbleStatus NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY stateChanged)

public:
    Scrobbler(PlaybackController *playback,
              AuthManager *auth,
              QObject *parent = nullptr);

    void loadSecrets();

    bool listenBrainzHasToken() const { return !m_listenBrainzToken.isEmpty(); }
    QString listenBrainzUser() const { return m_listenBrainzUser; }
    QString listenBrainzStatus() const { return m_listenBrainzStatus; }
    bool isLastFmConfigured() const;
    bool lastFmHasSecret() const { return !m_lastFmApiSecret.isEmpty(); }
    bool lastFmHasSession() const { return !m_lastFmSessionKey.isEmpty(); }
    bool lastFmPendingAuth() const { return !m_lastFmPendingToken.isEmpty(); }
    QString lastFmUsername() const;
    QString lastFmStatus() const { return m_lastFmStatus; }
    QString lastScrobbleStatus() const { return m_lastScrobbleStatus; }
    bool isBusy() const { return m_busy; }

    Q_INVOKABLE void saveListenBrainzToken(const QString &token);
    Q_INVOKABLE void clearListenBrainzToken();

    Q_INVOKABLE void saveLastFmCredentials(const QString &apiKey,
                                           const QString &apiSecret,
                                           const QString &sessionKey);
    Q_INVOKABLE void startLastFmBrowserAuth(const QString &apiKey, const QString &apiSecret);
    Q_INVOKABLE void completeLastFmBrowserAuth();
    Q_INVOKABLE void clearLastFmCredentials();

    static QJsonObject buildListenBrainzPayload(const TrackItem &track,
                                                bool isNowPlaying,
                                                qint64 startedAtEpoch = 0);
    static QString signLastFmParams(const QMap<QString, QString> &params, const QString &apiSecret);
    static QByteArray buildLastFmSignedFormBody(QMap<QString, QString> params, const QString &apiSecret);

signals:
    void stateChanged();

private slots:
    void onTrackNowPlaying(const KytMusic::TrackItem &track);
    void onTrackScrobbleQualified(const KytMusic::TrackItem &track,
                                  qint64 startedAtEpoch,
                                  int listenedSeconds);

private:
    bool isAnonymous() const;
    void setBusy(bool busy);
    void validateListenBrainzToken(const QString &token);
    void submitListenBrainz(const TrackItem &track, bool isNowPlaying, qint64 startedAtEpoch);
    void submitLastFm(const TrackItem &track, bool isNowPlaying, qint64 startedAtEpoch);
    void persistLastFmSecrets(const QString &apiSecret, const QString &sessionKey);

    PlaybackController *m_playback = nullptr;
    AuthManager *m_auth = nullptr;
    QNetworkAccessManager *m_nam = nullptr;

    QString m_listenBrainzToken;
    QString m_listenBrainzUser;
    QString m_listenBrainzStatus;

    QString m_lastFmApiSecret;
    QString m_lastFmSessionKey;
    QString m_lastFmPendingToken;
    QString m_lastFmStatus;

    QString m_lastScrobbleStatus;
    bool m_busy = false;
};

} // namespace KytMusic
