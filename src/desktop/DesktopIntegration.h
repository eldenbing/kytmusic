#pragma once

#include "ytm/YtmTypes.h"

#include <QObject>
#include <functional>

namespace KytMusic {

class MpvController;
class PlaybackController;

class DesktopIntegration : public QObject
{
    Q_OBJECT

public:
    DesktopIntegration(PlaybackController *playback, MpvController *mpv, QObject *parent = nullptr);

    void initializeShortcuts();
    void setWindowActiveProvider(std::function<bool()> isWindowActive);

signals:
    void toggleWindowRequested();

private slots:
    void onTrackStarted(const KytMusic::TrackItem &track, const QString &artPath);

private:
    PlaybackController *m_playback = nullptr;
    MpvController *m_mpv = nullptr;
    std::function<bool()> m_isWindowActive;
};

} // namespace KytMusic
