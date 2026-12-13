#include "TrayController.h"

#include "player/MpvController.h"
#include "player/PlaybackController.h"

#include <KStatusNotifierItem>
#include <QAction>
#include <QIcon>
#include <QMenu>

namespace KytMusic {

TrayController::TrayController(PlaybackController *playback, MpvController *mpv, QObject *parent)
    : QObject(parent)
    , m_playback(playback)
    , m_mpv(mpv)
{
}

TrayController::~TrayController()
{
    delete m_menu;
}

void TrayController::initialize()
{
    if (m_sni) {
        return;
    }

    m_sni = new KStatusNotifierItem(QStringLiteral("kytmusic"), this);
    m_sni->setCategory(KStatusNotifierItem::ApplicationStatus);
    m_sni->setTitle(QStringLiteral("KytMusic"));
    m_sni->setStatus(KStatusNotifierItem::Active);
    m_sni->setStandardActionsEnabled(false);

    const QIcon appIcon = QIcon::fromTheme(QStringLiteral("org.kde.kytmusic"),
                                           QIcon::fromTheme(QStringLiteral("media-playback-start")));
    m_sni->setIconByPixmap(appIcon);

    m_menu = new QMenu();
    m_playPauseAction = m_menu->addAction(QIcon::fromTheme(QStringLiteral("media-playback-start")), QStringLiteral("Play"));
    connect(m_playPauseAction, &QAction::triggered, m_mpv, &MpvController::togglePlayPause);

    auto *prevAction = m_menu->addAction(QIcon::fromTheme(QStringLiteral("media-skip-backward")), QStringLiteral("Previous"));
    connect(prevAction, &QAction::triggered, m_playback, &PlaybackController::previous);

    auto *nextAction = m_menu->addAction(QIcon::fromTheme(QStringLiteral("media-skip-forward")), QStringLiteral("Next"));
    connect(nextAction, &QAction::triggered, m_playback, &PlaybackController::next);

    m_likeAction = m_menu->addAction(QIcon::fromTheme(QStringLiteral("emblem-favorite")), QStringLiteral("Like Track"));
    connect(m_likeAction, &QAction::triggered, m_playback, &PlaybackController::toggleLikeCurrent);

    m_menu->addSeparator();

    auto *showAction = m_menu->addAction(QIcon::fromTheme(QStringLiteral("window")), QStringLiteral("Show / Hide KytMusic"));
    connect(showAction, &QAction::triggered, this, &TrayController::toggleWindowRequested);

    auto *quitAction = m_menu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), QStringLiteral("Quit"));
    connect(quitAction, &QAction::triggered, this, &TrayController::quitRequested);

    m_sni->setContextMenu(m_menu);

    connect(m_sni, &KStatusNotifierItem::activateRequested, this, [this](bool, const QPoint &) {
        emit toggleWindowRequested();
    });
    connect(m_sni, &KStatusNotifierItem::secondaryActivateRequested, this, [this](const QPoint &) {
        m_mpv->togglePlayPause();
    });

    connect(m_playback, &PlaybackController::currentTrackChanged, this, &TrayController::updateState);
    connect(m_mpv, &MpvController::playbackStateChanged, this, &TrayController::updateState);
    updateState();
}

void TrayController::updateState()
{
    if (!m_sni) {
        return;
    }
    const bool playing = m_mpv && m_mpv->isPlaying();
    m_playPauseAction->setText(playing ? QStringLiteral("Pause") : QStringLiteral("Play"));
    m_playPauseAction->setIcon(QIcon::fromTheme(playing ? QStringLiteral("media-playback-pause")
                                                        : QStringLiteral("media-playback-start")));

    const TrackItem track = m_playback ? m_playback->currentTrack() : TrackItem{};
    if (track.isValid()) {
        m_sni->setToolTip(QStringLiteral("org.kde.kytmusic"),
                          track.title,
                          track.artistDisplay());
        const bool liked = (track.likeStatus == QStringLiteral("LIKE"));
        m_likeAction->setText(liked ? QStringLiteral("Remove Like") : QStringLiteral("Like Track"));
        m_likeAction->setEnabled(true);
    } else {
        m_sni->setToolTip(QStringLiteral("org.kde.kytmusic"),
                          QStringLiteral("KytMusic"),
                          QStringLiteral("Idle"));
        m_likeAction->setEnabled(false);
    }
}

} // namespace KytMusic
