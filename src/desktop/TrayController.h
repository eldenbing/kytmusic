#pragma once

#include <QObject>

class KStatusNotifierItem;
class QAction;
class QMenu;

namespace KytMusic {

class MpvController;
class PlaybackController;

class TrayController : public QObject
{
    Q_OBJECT

public:
    TrayController(PlaybackController *playback, MpvController *mpv, QObject *parent = nullptr);
    ~TrayController() override;

    void initialize();

signals:
    void toggleWindowRequested();
    void quitRequested();

private:
    void updateState();

    PlaybackController *m_playback = nullptr;
    MpvController *m_mpv = nullptr;
    KStatusNotifierItem *m_sni = nullptr;
    QMenu *m_menu = nullptr;
    QAction *m_playPauseAction = nullptr;
    QAction *m_likeAction = nullptr;
};

} // namespace KytMusic
