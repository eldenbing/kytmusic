#pragma once

#include "ytm/YtmTypes.h"

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

class QLocalSocket;

namespace KytMusic {

class AuthManager;
class MpvController;
class PlaybackController;

class DiscordRpcController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)

public:
    DiscordRpcController(PlaybackController *playback,
                         MpvController *mpv,
                         AuthManager *auth,
                         QObject *parent = nullptr);
    ~DiscordRpcController() override;

    bool isConnected() const { return m_handshakeComplete; }

    void start();
    void clearPresence();

    static QStringList candidateSocketPaths(const QString &xdgRuntimeDir = QString(),
                                            const QString &tmpDir = QString());
    static QByteArray encodeFrame(quint32 opcode, const QByteArray &jsonPayload);
    static QJsonObject buildSetActivityPayload(const TrackItem &track,
                                               bool playing,
                                               double positionSeconds,
                                               double durationSeconds,
                                               qint64 nowEpochSec,
                                               const QString &nonce,
                                               qint64 pid);

signals:
    void connectedChanged();

private:
    void onSettingsChanged();
    void scheduleReconnect();
    void attemptConnect();
    void connectNextCandidate();
    void disconnectSocket();
    void sendHandshake();
    void sendFrame(quint32 opcode, const QJsonObject &obj);
    void updatePresence(bool force = false);
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError();
    void onReadyRead();

    PlaybackController *m_playback = nullptr;
    MpvController *m_mpv = nullptr;
    AuthManager *m_auth = nullptr;
    QLocalSocket *m_socket = nullptr;
    QTimer m_reconnectTimer;

    QStringList m_pendingCandidates;
    QByteArray m_rxBuffer;
    bool m_handshakeComplete = false;
    bool m_connecting = false;
    QString m_activeClientId;

    bool m_lastSentActive = false;
    QString m_lastSentVideoId;
    qint64 m_lastSentStartEpoch = -1;
};

} // namespace KytMusic
