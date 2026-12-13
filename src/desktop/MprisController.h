#pragma once

#include "player/MpvController.h"
#include "player/QueueManager.h"
#include "ytm/YtmTypes.h"

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

namespace KytMusic {

class PlaybackController;

class MprisController : public QObject
{
    Q_OBJECT

public:
    explicit MprisController(PlaybackController *playback,
                             QueueManager *queue,
                             MpvController *mpv,
                             QObject *parent = nullptr);

    void registerOnDBus();

    static QVariantMap buildMetadataMap(const TrackItem &track, const QString &localArtPath = QString());
    static QString playbackStatusString(MpvController::PlaybackState state);
    static QString loopStatusString(QueueManager::RepeatMode mode);

    // Root interface helpers
    void raiseWindow();
    void quitApp();

    // Player interface helpers
    void next();
    void previous();
    void pause();
    void playPause();
    void stop();
    void play();
    void seek(qlonglong offsetMicroseconds);
    void setPosition(const QDBusObjectPath &trackId, qlonglong positionMicroseconds);
    void openUri(const QString &uri);

    QString playbackStatus() const;
    QString loopStatus() const;
    void setLoopStatus(const QString &status);
    bool shuffle() const;
    void setShuffle(bool value);
    QVariantMap metadata() const;
    double volume() const;
    void setVolume(double vol);
    qlonglong positionMicroseconds() const;
    bool canGoNext() const;
    bool canGoPrevious() const;
    bool canPlay() const;
    bool canPause() const;
    bool canSeek() const;

signals:
    void raiseRequested();
    void quitRequested();
    void openUriRequested(const QString &uri);
    void seeked(qlonglong positionMicroseconds);

private:
    void emitPropertiesChanged(const QString &interfaceName, const QVariantMap &changedProps);

    PlaybackController *m_playback = nullptr;
    QueueManager *m_queue = nullptr;
    MpvController *m_mpv = nullptr;
    bool m_registered = false;
};

class MprisRootAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ canQuit CONSTANT)
    Q_PROPERTY(bool CanRaise READ canRaise CONSTANT)
    Q_PROPERTY(bool HasTrackList READ hasTrackList CONSTANT)
    Q_PROPERTY(QString Identity READ identity CONSTANT)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(QStringList SupportedUriSchemes READ supportedUriSchemes CONSTANT)
    Q_PROPERTY(QStringList SupportedMimeTypes READ supportedMimeTypes CONSTANT)

public:
    explicit MprisRootAdaptor(MprisController *controller);

    bool canQuit() const { return true; }
    bool canRaise() const { return true; }
    bool hasTrackList() const { return false; }
    QString identity() const { return QStringLiteral("KytMusic"); }
    QString desktopEntry() const { return QStringLiteral("org.kde.kytmusic"); }
    QStringList supportedUriSchemes() const { return {QStringLiteral("https"), QStringLiteral("kytmusic")}; }
    QStringList supportedMimeTypes() const { return {QStringLiteral("audio/mpeg"), QStringLiteral("audio/ogg")}; }

public slots:
    void Raise();
    void Quit();

private:
    MprisController *m_controller;
};

class MprisPlayerAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ playbackStatus)
    Q_PROPERTY(QString LoopStatus READ loopStatus WRITE setLoopStatus)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(double MinimumRate READ minimumRate CONSTANT)
    Q_PROPERTY(double MaximumRate READ maximumRate CONSTANT)
    Q_PROPERTY(bool CanGoNext READ canGoNext)
    Q_PROPERTY(bool CanGoPrevious READ canGoPrevious)
    Q_PROPERTY(bool CanPlay READ canPlay)
    Q_PROPERTY(bool CanPause READ canPause)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ canControl CONSTANT)

public:
    explicit MprisPlayerAdaptor(MprisController *controller);

    QString playbackStatus() const { return m_controller->playbackStatus(); }
    QString loopStatus() const { return m_controller->loopStatus(); }
    void setLoopStatus(const QString &status) { m_controller->setLoopStatus(status); }
    double rate() const { return 1.0; }
    void setRate(double) {}
    bool shuffle() const { return m_controller->shuffle(); }
    void setShuffle(bool s) { m_controller->setShuffle(s); }
    QVariantMap metadata() const { return m_controller->metadata(); }
    double volume() const { return m_controller->volume(); }
    void setVolume(double v) { m_controller->setVolume(v); }
    qlonglong position() const { return m_controller->positionMicroseconds(); }
    double minimumRate() const { return 1.0; }
    double maximumRate() const { return 1.0; }
    bool canGoNext() const { return m_controller->canGoNext(); }
    bool canGoPrevious() const { return m_controller->canGoPrevious(); }
    bool canPlay() const { return m_controller->canPlay(); }
    bool canPause() const { return m_controller->canPause(); }
    bool canSeek() const { return m_controller->canSeek(); }
    bool canControl() const { return true; }

public slots:
    void Next();
    void Previous();
    void Pause();
    void PlayPause();
    void Stop();
    void Play();
    void Seek(qlonglong Offset);
    void SetPosition(const QDBusObjectPath &TrackId, qlonglong Position);
    void OpenUri(const QString &Uri);

signals:
    void Seeked(qlonglong Position);

private:
    MprisController *m_controller;
};

} // namespace KytMusic
