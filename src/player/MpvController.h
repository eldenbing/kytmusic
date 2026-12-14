#pragma once

#include "StreamResolver.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <atomic>
#include <cstdint>
#include <mpv/client.h>

namespace KytMusic {

class MpvController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(PlaybackState playbackState READ playbackState NOTIFY playbackStateChanged)
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playbackStateChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(double bufferedPosition READ bufferedPosition NOTIFY bufferedPositionChanged)
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ isMuted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(QString audioCodec READ audioCodec NOTIFY streamInfoChanged)
    Q_PROPERTY(int audioBitrateKbps READ audioBitrateKbps NOTIFY streamInfoChanged)
    Q_PROPERTY(QString formatId READ formatId NOTIFY streamInfoChanged)
    Q_PROPERTY(QVariantList equalizerBands READ equalizerBandsVariant NOTIFY equalizerChanged)
    Q_PROPERTY(QString equalizerPreset READ equalizerPreset NOTIFY equalizerChanged)
    Q_PROPERTY(bool loudnessNormalization READ loudnessNormalization WRITE setLoudnessNormalization NOTIFY audioFiltersChanged)

public:
    enum class PlaybackState {
        Stopped,
        Loading,
        Playing,
        Paused
    };
    Q_ENUM(PlaybackState)

    explicit MpvController(QObject *parent = nullptr);
    ~MpvController() override;

    bool initialize();

    PlaybackState playbackState() const { return m_state; }
    bool isPlaying() const { return m_state == PlaybackState::Playing; }
    double position() const { return m_position; }
    double duration() const { return m_duration; }
    double bufferedPosition() const { return m_bufferedPosition; }
    int volume() const { return m_volume; }
    bool isMuted() const { return m_muted; }
    QString audioCodec() const { return m_audioCodec; }
    int audioBitrateKbps() const { return m_audioBitrateKbps; }
    QString formatId() const { return m_formatId; }
    QVariantList equalizerBandsVariant() const;
    QString equalizerPreset() const { return m_eqPreset; }
    bool loudnessNormalization() const { return m_loudnessNorm; }

    void loadStream(const ResolvedStream &stream, double startSeconds = 0.0);
    void setLoading();

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void setVolume(int vol);
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setEqualizerBand(int index, double gainDb);
    Q_INVOKABLE void applyEqualizerPreset(const QString &presetName);
    Q_INVOKABLE void setLoudnessNormalization(bool enabled);

    static QList<double> presetBands(const QString &presetName);

signals:
    void playbackStateChanged();
    void positionChanged();
    void durationChanged();
    void bufferedPositionChanged();
    void volumeChanged();
    void mutedChanged();
    void streamInfoChanged();
    void equalizerChanged();
    void audioFiltersChanged();
    void trackFinishedEof();
    void streamFailed(const QString &reason);
    void playRequestedWhenStopped();

private slots:
    void processEvents();

private:
    void handleEvent(mpv_event *event);
    void handlePropertyChange(mpv_event_property *prop);
    void applyAudioFilters();
    void saveEqualizerSettings() const;
    void updatePlaybackState();

    static void wakeupCallback(void *ctx);

    mpv_handle *m_mpv = nullptr;
    std::atomic<bool> m_wakeupPending{false};
    PlaybackState m_state = PlaybackState::Stopped;
    bool m_mpvPaused = false;
    bool m_coreIdle = true;
    bool m_hasFile = false;
    int64_t m_activePlaylistEntryId = 0;
    bool m_expectingNewFile = false;
    QString m_lastMpvError;
    double m_position = 0.0;
    double m_duration = 0.0;
    double m_bufferedPosition = 0.0;
    double m_lastEmittedPosition = -1.0;
    double m_lastEmittedBufferedPosition = -1.0;
    int m_volume = 80;
    bool m_muted = false;
    QString m_audioCodec;
    int m_audioBitrateKbps = 0;
    QString m_formatId;
    double m_currentLoudnessDb = 0.0;
    bool m_loudnessNorm = true;
    QString m_eqPreset = QStringLiteral("Flat");
    QList<double> m_eqBands;
    QTimer m_volumeSaveTimer;
};

} // namespace KytMusic
