#include "DiscordRpcController.h"

#include "auth/AuthManager.h"
#include "cache/ArtworkCache.h"
#include "kytmusic.h"
#include "player/MpvController.h"
#include "player/PlaybackController.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QUuid>
#include <QtEndian>
#include <cmath>
#include <cstring>

namespace KytMusic {

namespace {

constexpr quint32 kOpcodeHandshake = 0;
constexpr quint32 kOpcodeFrame = 1;
constexpr quint32 kOpcodeClose = 2;
constexpr quint32 kOpcodePing = 3;
constexpr quint32 kOpcodePong = 4;
constexpr int kReconnectIntervalMs = 10000;
constexpr auto kDefaultDiscordClientId = "463151177836658699";

QString clampDiscordField(const QString &raw)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }
    if (trimmed.size() == 1) {
        return trimmed + QChar(0x200B);
    }
    if (trimmed.size() > 128) {
        return trimmed.left(125) + QStringLiteral("...");
    }
    return trimmed;
}

QString effectiveClientId()
{
    const QString configured = KytMusicSettings::self()->discordClientId().trimmed();
    return configured.isEmpty() ? QString::fromLatin1(kDefaultDiscordClientId) : configured;
}

} // namespace

DiscordRpcController::DiscordRpcController(PlaybackController *playback,
                                           MpvController *mpv,
                                           AuthManager *auth,
                                           QObject *parent)
    : QObject(parent)
    , m_playback(playback)
    , m_mpv(mpv)
    , m_auth(auth)
{
    m_reconnectTimer.setSingleShot(true);
    m_reconnectTimer.setInterval(kReconnectIntervalMs);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &DiscordRpcController::attemptConnect);

    if (m_playback) {
        connect(m_playback, &PlaybackController::currentTrackChanged, this, [this]() {
            updatePresence(true);
        });
    }
    if (m_mpv) {
        connect(m_mpv, &MpvController::playbackStateChanged, this, [this]() {
            updatePresence(true);
        });
        connect(m_mpv, &MpvController::durationChanged, this, [this]() {
            updatePresence(true);
        });
        connect(m_mpv, &MpvController::positionChanged, this, [this]() {
            updatePresence(false);
        });
    }
    if (m_auth) {
        connect(m_auth, &AuthManager::authStateChanged, this, [this]() {
            updatePresence(true);
        });
    }

    auto *settings = KytMusicSettings::self();
    connect(settings, &KytMusicSettings::DiscordRichPresenceChanged,
            this, &DiscordRpcController::onSettingsChanged);
    connect(settings, &KytMusicSettings::DiscordClientIdChanged,
            this, &DiscordRpcController::onSettingsChanged);
}

DiscordRpcController::~DiscordRpcController()
{
    clearPresence();
    disconnectSocket();
}

void DiscordRpcController::start()
{
    onSettingsChanged();
}

void DiscordRpcController::clearPresence()
{
    if (!m_socket || !m_handshakeComplete) {
        return;
    }
    const QJsonObject payload = buildSetActivityPayload(
        TrackItem{},
        false,
        0.0,
        0.0,
        QDateTime::currentSecsSinceEpoch(),
        QUuid::createUuid().toString(QUuid::WithoutBraces),
        QCoreApplication::applicationPid());
    sendFrame(kOpcodeFrame, payload);
    m_socket->flush();
    m_lastSentActive = false;
    m_lastSentVideoId.clear();
    m_lastSentStartEpoch = -1;
}

QStringList DiscordRpcController::candidateSocketPaths(const QString &xdgRuntimeDir, const QString &tmpDir)
{
    QStringList paths;

#ifdef Q_OS_WIN
    Q_UNUSED(xdgRuntimeDir);
    Q_UNUSED(tmpDir);
    paths.reserve(10);
    for (int i = 0; i < 10; ++i) {
        paths.append(QStringLiteral(R"(\\.\pipe\discord-ipc-%1)").arg(i));
    }
#else
    const QString runtimeDir = xdgRuntimeDir.isEmpty()
                                   ? qEnvironmentVariable("XDG_RUNTIME_DIR")
                                   : xdgRuntimeDir;
    const QString fallbackTmp = tmpDir.isEmpty()
                                    ? QStringLiteral("/tmp")
                                    : tmpDir;

    QStringList baseDirs;
    if (!runtimeDir.isEmpty()) {
        baseDirs << runtimeDir
                 << QDir(runtimeDir).filePath(QStringLiteral("app/dev.vencord.Vesktop"))
                 << QDir(runtimeDir).filePath(QStringLiteral("app/com.discordapp.Discord"))
                 << QDir(runtimeDir).filePath(QStringLiteral("snap.discord"));
    }
    if (!baseDirs.contains(fallbackTmp)) {
        baseDirs << fallbackTmp;
    }

    paths.reserve(baseDirs.size() * 10);
    for (const QString &dir : std::as_const(baseDirs)) {
        const QDir d(dir);
        for (int i = 0; i < 10; ++i) {
            paths.append(d.filePath(QStringLiteral("discord-ipc-%1").arg(i)));
        }
    }
#endif

    return paths;
}

QByteArray DiscordRpcController::encodeFrame(quint32 opcode, const QByteArray &jsonPayload)
{
    QByteArray frame;
    frame.resize(8 + jsonPayload.size());
    const quint32 opLe = qToLittleEndian(opcode);
    const quint32 lenLe = qToLittleEndian(static_cast<quint32>(jsonPayload.size()));
    std::memcpy(frame.data(), &opLe, sizeof(quint32));
    std::memcpy(frame.data() + 4, &lenLe, sizeof(quint32));
    if (!jsonPayload.isEmpty()) {
        std::memcpy(frame.data() + 8, jsonPayload.constData(), static_cast<size_t>(jsonPayload.size()));
    }
    return frame;
}

QJsonObject DiscordRpcController::buildSetActivityPayload(const TrackItem &track,
                                                          bool playing,
                                                          double positionSeconds,
                                                          double durationSeconds,
                                                          qint64 nowEpochSec,
                                                          const QString &nonce,
                                                          qint64 pid)
{
    QJsonObject args{
        {QStringLiteral("pid"), pid},
    };

    if (!playing || !track.isValid()) {
        args.insert(QStringLiteral("activity"), QJsonValue::Null);
    } else {
        QJsonObject activity;
        activity.insert(QStringLiteral("type"), 2); // Listening

        const QString details = clampDiscordField(track.title);
        activity.insert(QStringLiteral("details"),
                        details.isEmpty() ? QStringLiteral("KytMusic") : details);

        const QString stateText = clampDiscordField(track.artistDisplay());
        if (!stateText.isEmpty()) {
            activity.insert(QStringLiteral("state"), stateText);
        }

        QJsonObject assets;
        const QString artUrl = ArtworkCache::upgradeArtworkUrl(track.thumbnailUrl, 544);
        if ((artUrl.startsWith(QStringLiteral("https://")) || artUrl.startsWith(QStringLiteral("http://")))
            && artUrl.size() <= 256) {
            assets.insert(QStringLiteral("large_image"), artUrl);
        }
        const QString albumText = clampDiscordField(track.album.title);
        if (!albumText.isEmpty()) {
            assets.insert(QStringLiteral("large_text"), albumText);
        }
        if (!assets.isEmpty()) {
            activity.insert(QStringLiteral("assets"), assets);
        }

        const qint64 posSec = qMax<qint64>(0, qRound64(positionSeconds));
        const qint64 startEpoch = qMax<qint64>(0, nowEpochSec - posSec);
        QJsonObject timestamps{
            {QStringLiteral("start"), startEpoch},
        };
        const qint64 durSec = (durationSeconds > 0.0)
                                  ? qRound64(durationSeconds)
                                  : static_cast<qint64>(qMax(0, track.durationSeconds));
        if (durSec > 0) {
            timestamps.insert(QStringLiteral("end"), startEpoch + durSec);
        }
        activity.insert(QStringLiteral("timestamps"), timestamps);

        args.insert(QStringLiteral("activity"), activity);
    }

    return QJsonObject{
        {QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY")},
        {QStringLiteral("args"), args},
        {QStringLiteral("nonce"), nonce},
    };
}

void DiscordRpcController::onSettingsChanged()
{
    const bool enabled = KytMusicSettings::self()->discordRichPresence();
    if (!enabled) {
        m_reconnectTimer.stop();
        clearPresence();
        disconnectSocket();
        return;
    }

    const QString desiredClientId = effectiveClientId();
    if (m_handshakeComplete && m_activeClientId != desiredClientId) {
        clearPresence();
        disconnectSocket();
    }

    if (!m_socket || (!m_handshakeComplete && !m_connecting)) {
        attemptConnect();
    } else if (m_handshakeComplete) {
        updatePresence(true);
    }
}

void DiscordRpcController::scheduleReconnect()
{
    if (!KytMusicSettings::self()->discordRichPresence()) {
        m_reconnectTimer.stop();
        return;
    }
    if (!m_reconnectTimer.isActive()) {
        m_reconnectTimer.start();
    }
}

void DiscordRpcController::attemptConnect()
{
    if (!KytMusicSettings::self()->discordRichPresence() || m_connecting || m_handshakeComplete) {
        return;
    }

    m_pendingCandidates.clear();
    const QStringList allCandidates = candidateSocketPaths();
#ifdef Q_OS_WIN
    m_pendingCandidates = allCandidates;
#else
    for (const QString &path : allCandidates) {
        if (QFileInfo::exists(path)) {
            m_pendingCandidates.append(path);
        }
    }
#endif

    if (m_pendingCandidates.isEmpty()) {
        scheduleReconnect();
        return;
    }

    connectNextCandidate();
}

void DiscordRpcController::connectNextCandidate()
{
    if (!KytMusicSettings::self()->discordRichPresence()) {
        m_connecting = false;
        return;
    }
    if (m_pendingCandidates.isEmpty()) {
        m_connecting = false;
        scheduleReconnect();
        return;
    }

    disconnectSocket();

    m_connecting = true;
    m_socket = new QLocalSocket(this);
    connect(m_socket, &QLocalSocket::connected, this, &DiscordRpcController::onSocketConnected);
    connect(m_socket, &QLocalSocket::disconnected, this, &DiscordRpcController::onSocketDisconnected);
    connect(m_socket, &QLocalSocket::readyRead, this, &DiscordRpcController::onReadyRead);
    connect(m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
        onSocketError();
    });

    const QString path = m_pendingCandidates.takeFirst();
    m_socket->connectToServer(path);
}

void DiscordRpcController::disconnectSocket()
{
    m_connecting = false;
    m_rxBuffer.clear();
    const bool wasConnected = m_handshakeComplete;
    m_handshakeComplete = false;
    m_lastSentActive = false;
    m_lastSentVideoId.clear();
    m_lastSentStartEpoch = -1;

    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    if (wasConnected) {
        emit connectedChanged();
    }
}

void DiscordRpcController::sendHandshake()
{
    if (!m_socket) {
        return;
    }
    m_activeClientId = effectiveClientId();
    const QJsonObject handshake{
        {QStringLiteral("v"), 1},
        {QStringLiteral("client_id"), m_activeClientId},
    };
    sendFrame(kOpcodeHandshake, handshake);
}

void DiscordRpcController::sendFrame(quint32 opcode, const QJsonObject &obj)
{
    if (!m_socket || m_socket->state() != QLocalSocket::ConnectedState) {
        return;
    }
    const QByteArray json = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    m_socket->write(encodeFrame(opcode, json));
}

void DiscordRpcController::updatePresence(bool force)
{
    if (!KytMusicSettings::self()->discordRichPresence()) {
        return;
    }

    if (!m_handshakeComplete) {
        if (!m_connecting && m_playback && m_playback->hasTrack() && m_mpv && m_mpv->isPlaying()) {
            attemptConnect();
        }
        return;
    }

    const bool anonymous = m_auth && m_auth->isAnonymousMode();
    const TrackItem track = m_playback ? m_playback->currentTrack() : TrackItem{};
    const bool shouldShow = !anonymous && m_playback && m_playback->hasTrack() && track.isValid() && m_mpv && m_mpv->isPlaying();
    const qint64 nowEpoch = QDateTime::currentSecsSinceEpoch();

    if (!shouldShow) {
        if (!force && !m_lastSentActive) {
            return;
        }
        const QJsonObject payload = buildSetActivityPayload(
            TrackItem{},
            false,
            0.0,
            0.0,
            nowEpoch,
            QUuid::createUuid().toString(QUuid::WithoutBraces),
            QCoreApplication::applicationPid());
        sendFrame(kOpcodeFrame, payload);
        m_lastSentActive = false;
        m_lastSentVideoId.clear();
        m_lastSentStartEpoch = -1;
        return;
    }

    const double pos = m_mpv->position();
    const double dur = m_mpv->duration();
    const qint64 expectedStart = qMax<qint64>(0, nowEpoch - qMax<qint64>(0, qRound64(pos)));

    if (!force && m_lastSentActive && m_lastSentVideoId == track.videoId
        && m_lastSentStartEpoch >= 0 && std::abs(expectedStart - m_lastSentStartEpoch) < 3) {
        return;
    }

    const QJsonObject payload = buildSetActivityPayload(
        track,
        true,
        pos,
        dur,
        nowEpoch,
        QUuid::createUuid().toString(QUuid::WithoutBraces),
        QCoreApplication::applicationPid());
    sendFrame(kOpcodeFrame, payload);
    m_lastSentActive = true;
    m_lastSentVideoId = track.videoId;
    m_lastSentStartEpoch = expectedStart;
}

void DiscordRpcController::onSocketConnected()
{
    m_connecting = false;
    m_pendingCandidates.clear();
    m_reconnectTimer.stop();
    sendHandshake();
}

void DiscordRpcController::onSocketDisconnected()
{
    disconnectSocket();
    scheduleReconnect();
}

void DiscordRpcController::onSocketError()
{
    if (!m_handshakeComplete && !m_pendingCandidates.isEmpty()) {
        connectNextCandidate();
        return;
    }
    disconnectSocket();
    scheduleReconnect();
}

void DiscordRpcController::onReadyRead()
{
    if (!m_socket) {
        return;
    }
    m_rxBuffer.append(m_socket->readAll());

    while (m_rxBuffer.size() >= 8) {
        quint32 opcode = 0;
        quint32 length = 0;
        std::memcpy(&opcode, m_rxBuffer.constData(), sizeof(quint32));
        std::memcpy(&length, m_rxBuffer.constData() + 4, sizeof(quint32));
        opcode = qFromLittleEndian(opcode);
        length = qFromLittleEndian(length);

        if (length > 1024U * 1024U) {
            disconnectSocket();
            scheduleReconnect();
            return;
        }
        if (m_rxBuffer.size() < 8 + static_cast<qsizetype>(length)) {
            return;
        }

        const QByteArray payload = m_rxBuffer.mid(8, static_cast<qsizetype>(length));
        m_rxBuffer.remove(0, 8 + static_cast<qsizetype>(length));

        if (opcode == kOpcodeClose) {
            disconnectSocket();
            scheduleReconnect();
            return;
        }
        if (opcode == kOpcodePing) {
            if (m_socket && m_socket->state() == QLocalSocket::ConnectedState) {
                m_socket->write(encodeFrame(kOpcodePong, payload));
            }
            continue;
        }
        if (opcode == kOpcodeFrame) {
            const QJsonObject msg = QJsonDocument::fromJson(payload).object();
            const QString cmd = msg.value(QStringLiteral("cmd")).toString();
            const QString evt = msg.value(QStringLiteral("evt")).toString();
            if (!m_handshakeComplete
                && cmd == QStringLiteral("DISPATCH")
                && evt == QStringLiteral("READY")) {
                m_handshakeComplete = true;
                emit connectedChanged();
                updatePresence(true);
            }
        }
    }
}

} // namespace KytMusic
