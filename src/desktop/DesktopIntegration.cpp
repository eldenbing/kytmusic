#include "DesktopIntegration.h"

#include "cache/ArtworkCache.h"
#include "kytmusic.h"
#include "player/MpvController.h"
#include "player/PlaybackController.h"

#include <KGlobalAccel>
#include <KNotification>
#include <QAction>
#include <QPixmap>

namespace KytMusic {

DesktopIntegration::DesktopIntegration(PlaybackController *playback, MpvController *mpv, QObject *parent)
    : QObject(parent)
    , m_playback(playback)
    , m_mpv(mpv)
{
    if (m_playback) {
        connect(m_playback, &PlaybackController::trackStartedNotification,
                this, &DesktopIntegration::onTrackStarted);
    }
}

void DesktopIntegration::setWindowActiveProvider(std::function<bool()> isWindowActive)
{
    m_isWindowActive = std::move(isWindowActive);
}

void DesktopIntegration::initializeShortcuts()
{
    auto *playPause = new QAction(QStringLiteral("Play / Pause"), this);
    playPause->setObjectName(QStringLiteral("kytmusic_play_pause"));
    connect(playPause, &QAction::triggered, m_mpv, &MpvController::togglePlayPause);
    KGlobalAccel::setGlobalShortcut(playPause, QList<QKeySequence>{});

    auto *nextTrack = new QAction(QStringLiteral("Next Track"), this);
    nextTrack->setObjectName(QStringLiteral("kytmusic_next"));
    connect(nextTrack, &QAction::triggered, m_playback, &PlaybackController::next);
    KGlobalAccel::setGlobalShortcut(nextTrack, QList<QKeySequence>{});

    auto *prevTrack = new QAction(QStringLiteral("Previous Track"), this);
    prevTrack->setObjectName(QStringLiteral("kytmusic_previous"));
    connect(prevTrack, &QAction::triggered, m_playback, &PlaybackController::previous);
    KGlobalAccel::setGlobalShortcut(prevTrack, QList<QKeySequence>{});

    auto *likeTrack = new QAction(QStringLiteral("Like Current Track"), this);
    likeTrack->setObjectName(QStringLiteral("kytmusic_like"));
    connect(likeTrack, &QAction::triggered, m_playback, &PlaybackController::toggleLikeCurrent);
    KGlobalAccel::setGlobalShortcut(likeTrack, QList<QKeySequence>{});

    auto *toggleWin = new QAction(QStringLiteral("Show / Hide KytMusic"), this);
    toggleWin->setObjectName(QStringLiteral("kytmusic_toggle_window"));
    connect(toggleWin, &QAction::triggered, this, &DesktopIntegration::toggleWindowRequested);
    KGlobalAccel::setGlobalShortcut(toggleWin, QList<QKeySequence>{});
}

void DesktopIntegration::onTrackStarted(const TrackItem &track, const QString &artPath)
{
    if (!KytMusicSettings::self()->trackChangeNotifications()) {
        return;
    }
    if (m_isWindowActive && m_isWindowActive()) {
        return;
    }
    QPixmap pix;
    if (!artPath.isEmpty()) {
        pix = QPixmap::fromImage(ArtworkCache::decodeScaledImage(artPath, QSize(128, 128)));
    }
    KNotification::event(KNotification::Notification,
                         track.title,
                         track.artistDisplay(),
                         pix,
                         KNotification::CloseOnTimeout);
}

} // namespace KytMusic
