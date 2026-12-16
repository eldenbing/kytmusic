#pragma once

#include <QObject>

#ifdef Q_OS_WIN
#include <QIcon>
class QSystemTrayIcon;
#else
class KStatusNotifierItem;
#endif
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
#ifdef Q_OS_WIN
    void showNotification(const QString &title, const QString &body, const QIcon &icon = {});
#endif

signals:
    void toggleWindowRequested();
    void quitRequested();

private:
    void updateState();

    PlaybackController *m_playback = nullptr;
    MpvController *m_mpv = nullptr;
#ifdef Q_OS_WIN
    QSystemTrayIcon *m_trayIcon = nullptr;
#else
    KStatusNotifierItem *m_sni = nullptr;
#endif
    QMenu *m_menu = nullptr;
    QAction *m_playPauseAction = nullptr;
    QAction *m_likeAction = nullptr;
};

} // namespace KytMusic
