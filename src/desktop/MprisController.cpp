#include "MprisController.h"

#include "player/PlaybackController.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QRegularExpression>
#include <QUrl>

namespace KytMusic {

namespace {
constexpr auto kMprisPath = "/org/mpris/MediaPlayer2";
constexpr auto kMprisService = "org.mpris.MediaPlayer2.kytmusic";
} // namespace

MprisController::MprisController(PlaybackController *playback,
                                 QueueManager *queue,
                                 MpvController *mpv,
                                 QObject *parent)
    : QObject(parent)
    , m_playback(playback)
    , m_queue(queue)
    , m_mpv(mpv)
{
    new MprisRootAdaptor(this);
    auto *playerAdaptor = new MprisPlayerAdaptor(this);
    connect(this, &MprisController::seeked, playerAdaptor, &MprisPlayerAdaptor::Seeked);

    if (m_mpv) {
        connect(m_mpv, &MpvController::playbackStateChanged, this, [this]() {
            emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                  {
                                      {QStringLiteral("PlaybackStatus"), playbackStatus()},
                                      {QStringLiteral("CanPlay"), canPlay()},
                                      {QStringLiteral("CanPause"), canPause()},
                                  });
        });
        connect(m_mpv, &MpvController::volumeChanged, this, [this]() {
            emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                  {{QStringLiteral("Volume"), volume()}});
        });
    }
    if (m_playback) {
        connect(m_playback, &PlaybackController::currentTrackChanged, this, [this]() {
            emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                  {
                                      {QStringLiteral("Metadata"), metadata()},
                                      {QStringLiteral("CanSeek"), canSeek()},
                                      {QStringLiteral("CanPlay"), canPlay()},
                                      {QStringLiteral("CanPause"), canPause()},
                                  });
        });
        connect(m_playback, &PlaybackController::currentArtworkPathChanged, this, [this]() {
            emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                  {{QStringLiteral("Metadata"), metadata()}});
        });
    }
    if (m_queue) {
        connect(m_queue, &QueueManager::queueChanged, this, [this]() {
            emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                  {
                                      {QStringLiteral("CanGoNext"), canGoNext()},
                                      {QStringLiteral("CanGoPrevious"), canGoPrevious()},
                                  });
        });
        connect(m_queue, &QueueManager::shuffleChanged, this, [this]() {
            emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                  {{QStringLiteral("Shuffle"), shuffle()}});
        });
        connect(m_queue, &QueueManager::repeatModeChanged, this, [this]() {
            emitPropertiesChanged(QStringLiteral("org.mpris.MediaPlayer2.Player"),
                                  {{QStringLiteral("LoopStatus"), loopStatus()}});
        });
    }
}

void MprisController::registerOnDBus()
{
    if (m_registered) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    bus.registerObject(QString::fromLatin1(kMprisPath), this);
    bus.registerService(QString::fromLatin1(kMprisService));
    m_registered = true;
}

QVariantMap MprisController::buildMetadataMap(const TrackItem &track, const QString &localArtPath)
{
    if (!track.isValid()) {
        return QVariantMap{};
    }

    QString sanitizedId = track.videoId;
    sanitizedId.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")), QStringLiteral("_"));
    const QDBusObjectPath trackPath(QStringLiteral("/org/kde/kytmusic/Track/%1").arg(sanitizedId));

    QStringList artistList;
    for (const auto &a : track.artists) {
        if (!a.name.isEmpty()) {
            artistList.append(a.name);
        }
    }

    QVariantMap map{
        {QStringLiteral("mpris:trackid"), QVariant::fromValue(trackPath)},
        {QStringLiteral("mpris:length"), static_cast<qlonglong>(track.durationSeconds) * 1000000LL},
        {QStringLiteral("xesam:title"), track.title},
        {QStringLiteral("xesam:artist"), artistList},
        {QStringLiteral("xesam:album"), track.album.title},
        {QStringLiteral("xesam:url"), QStringLiteral("https://music.youtube.com/watch?v=%1").arg(track.videoId)},
    };

    if (!localArtPath.isEmpty()) {
        map.insert(QStringLiteral("mpris:artUrl"), QUrl::fromLocalFile(localArtPath).toString());
    } else if (!track.thumbnailUrl.isEmpty()) {
        map.insert(QStringLiteral("mpris:artUrl"), track.thumbnailUrl);
    }

    return map;
}

QString MprisController::playbackStatusString(MpvController::PlaybackState state)
{
    switch (state) {
    case MpvController::PlaybackState::Playing:
    case MpvController::PlaybackState::Loading:
        return QStringLiteral("Playing");
    case MpvController::PlaybackState::Paused:
        return QStringLiteral("Paused");
    case MpvController::PlaybackState::Stopped:
        return QStringLiteral("Stopped");
    }
    return QStringLiteral("Stopped");
}

QString MprisController::loopStatusString(QueueManager::RepeatMode mode)
{
    switch (mode) {
    case QueueManager::RepeatMode::Off:
        return QStringLiteral("None");
    case QueueManager::RepeatMode::All:
        return QStringLiteral("Playlist");
    case QueueManager::RepeatMode::One:
        return QStringLiteral("Track");
    }
    return QStringLiteral("None");
}

void MprisController::raiseWindow()
{
    emit raiseRequested();
}

void MprisController::quitApp()
{
    emit quitRequested();
}

void MprisController::next()
{
    if (m_playback) {
        m_playback->next();
    }
}

void MprisController::previous()
{
    if (m_playback) {
        m_playback->previous();
    }
}

void MprisController::pause()
{
    if (m_mpv) {
        m_mpv->pause();
    }
}

void MprisController::playPause()
{
    if (m_mpv) {
        m_mpv->togglePlayPause();
    }
}

void MprisController::stop()
{
    if (m_mpv) {
        m_mpv->stop();
    }
}

void MprisController::play()
{
    if (m_mpv) {
        m_mpv->play();
    }
}

void MprisController::seek(qlonglong offsetMicroseconds)
{
    if (!m_mpv) {
        return;
    }
    const double target = qMax(0.0, m_mpv->position() + static_cast<double>(offsetMicroseconds) / 1000000.0);
    m_mpv->seek(target);
    emit seeked(static_cast<qlonglong>(target * 1000000.0));
}

void MprisController::setPosition(const QDBusObjectPath &, qlonglong positionMicroseconds)
{
    if (!m_mpv) {
        return;
    }
    const double target = qMax(0.0, static_cast<double>(positionMicroseconds) / 1000000.0);
    m_mpv->seek(target);
    emit seeked(positionMicroseconds);
}

void MprisController::openUri(const QString &uri)
{
    emit openUriRequested(uri);
}

QString MprisController::playbackStatus() const
{
    return m_mpv ? playbackStatusString(m_mpv->playbackState()) : QStringLiteral("Stopped");
}

QString MprisController::loopStatus() const
{
    return m_queue ? loopStatusString(m_queue->repeatMode()) : QStringLiteral("None");
}

void MprisController::setLoopStatus(const QString &status)
{
    if (!m_queue) {
        return;
    }
    if (status == QStringLiteral("Track")) {
        m_queue->setRepeatMode(QueueManager::RepeatMode::One);
    } else if (status == QStringLiteral("Playlist")) {
        m_queue->setRepeatMode(QueueManager::RepeatMode::All);
    } else {
        m_queue->setRepeatMode(QueueManager::RepeatMode::Off);
    }
}

bool MprisController::shuffle() const
{
    return m_queue ? m_queue->isShuffle() : false;
}

void MprisController::setShuffle(bool value)
{
    if (m_queue) {
        m_queue->setShuffle(value);
    }
}

QVariantMap MprisController::metadata() const
{
    if (!m_playback) {
        return QVariantMap{};
    }
    return buildMetadataMap(m_playback->currentTrack(), m_playback->currentArtworkPath());
}

double MprisController::volume() const
{
    return m_mpv ? (static_cast<double>(m_mpv->volume()) / 100.0) : 0.8;
}

void MprisController::setVolume(double vol)
{
    if (m_mpv) {
        m_mpv->setVolume(qRound(qBound(0.0, vol, 1.0) * 100.0));
    }
}

qlonglong MprisController::positionMicroseconds() const
{
    return m_mpv ? static_cast<qlonglong>(m_mpv->position() * 1000000.0) : 0;
}

bool MprisController::canGoNext() const
{
    return m_queue ? m_queue->hasNext() : false;
}

bool MprisController::canGoPrevious() const
{
    return m_queue ? m_queue->hasPrevious() : false;
}

bool MprisController::canPlay() const
{
    return m_playback ? m_playback->hasTrack() : false;
}

bool MprisController::canPause() const
{
    return m_playback ? m_playback->hasTrack() : false;
}

bool MprisController::canSeek() const
{
    return m_playback ? m_playback->hasTrack() : false;
}

void MprisController::emitPropertiesChanged(const QString &interfaceName, const QVariantMap &changedProps)
{
    if (!m_registered || changedProps.isEmpty()) {
        return;
    }
    QDBusMessage sig = QDBusMessage::createSignal(
        QString::fromLatin1(kMprisPath),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("PropertiesChanged"));
    sig << interfaceName << changedProps << QStringList{};
    QDBusConnection::sessionBus().send(sig);
}

MprisRootAdaptor::MprisRootAdaptor(MprisController *controller)
    : QDBusAbstractAdaptor(controller)
    , m_controller(controller)
{
}

void MprisRootAdaptor::Raise()
{
    m_controller->raiseWindow();
}

void MprisRootAdaptor::Quit()
{
    m_controller->quitApp();
}

MprisPlayerAdaptor::MprisPlayerAdaptor(MprisController *controller)
    : QDBusAbstractAdaptor(controller)
    , m_controller(controller)
{
}

void MprisPlayerAdaptor::Next() { m_controller->next(); }
void MprisPlayerAdaptor::Previous() { m_controller->previous(); }
void MprisPlayerAdaptor::Pause() { m_controller->pause(); }
void MprisPlayerAdaptor::PlayPause() { m_controller->playPause(); }
void MprisPlayerAdaptor::Stop() { m_controller->stop(); }
void MprisPlayerAdaptor::Play() { m_controller->play(); }
void MprisPlayerAdaptor::Seek(qlonglong Offset) { m_controller->seek(Offset); }
void MprisPlayerAdaptor::SetPosition(const QDBusObjectPath &TrackId, qlonglong Position)
{
    m_controller->setPosition(TrackId, Position);
}
void MprisPlayerAdaptor::OpenUri(const QString &Uri) { m_controller->openUri(Uri); }

} // namespace KytMusic
