#include "MpvController.h"

#include "kytmusic.h"

#include <QMetaObject>
#include <QStringList>
#include <algorithm>
#include <array>
#include <vector>

#ifdef Q_OS_WIN
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#endif

namespace KytMusic {

namespace {
constexpr std::array<int, 10> kEqFrequencies = {31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
} // namespace

void MpvController::wakeupCallback(void *ctx)
{
    auto *self = static_cast<MpvController *>(ctx);
    if (!self->m_wakeupPending.exchange(true, std::memory_order_acq_rel)) {
        QMetaObject::invokeMethod(self, "processEvents", Qt::QueuedConnection);
    }
}

MpvController::MpvController(QObject *parent)
    : QObject(parent)
    , m_eqBands(10, 0.0)
{
    const auto *s = KytMusicSettings::self();
    m_volume = qBound(0, s->volume(), 100);
    m_muted = s->muted();
    m_loudnessNorm = s->loudnessNormalization();
    m_eqPreset = s->equalizerPreset();

    const QStringList bandParts = s->equalizerBands().split(QLatin1Char(','));
    if (bandParts.size() == 10) {
        for (int i = 0; i < 10; ++i) {
            m_eqBands[i] = qBound(-12.0, bandParts.at(i).toDouble(), 12.0);
        }
    }

    m_volumeSaveTimer.setSingleShot(true);
    m_volumeSaveTimer.setInterval(300);
    connect(&m_volumeSaveTimer, &QTimer::timeout, this, []() {
        KytMusicSettings::self()->save();
    });
}

MpvController::~MpvController()
{
    if (m_volumeSaveTimer.isActive()) {
        m_volumeSaveTimer.stop();
        KytMusicSettings::self()->save();
    }
    if (m_mpv) {
        mpv_set_wakeup_callback(m_mpv, nullptr, nullptr);
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
    }
}

bool MpvController::initialize()
{
    if (m_mpv) {
        return true;
    }

    m_mpv = mpv_create();
    if (!m_mpv) {
        return false;
    }

    mpv_set_option_string(m_mpv, "vid", "no");
    mpv_set_option_string(m_mpv, "vo", "null");
#ifdef Q_OS_WIN
    mpv_set_option_string(m_mpv, "ao", "wasapi,auto");
#else
    mpv_set_option_string(m_mpv, "ao", "pipewire");
#endif
    mpv_set_option_string(m_mpv, "config", "no");
    mpv_set_option_string(m_mpv, "load-scripts", "no");
    mpv_set_option_string(m_mpv, "load-auto-profiles", "no");
    mpv_set_option_string(m_mpv, "load-commands", "no");
    mpv_set_option_string(m_mpv, "load-console", "no");
    mpv_set_option_string(m_mpv, "load-context-menu", "no");
    mpv_set_option_string(m_mpv, "load-positioning", "no");
    mpv_set_option_string(m_mpv, "load-select", "no");
    mpv_set_option_string(m_mpv, "load-stats-overlay", "no");
    mpv_set_option_string(m_mpv, "osc", "no");
    mpv_set_option_string(m_mpv, "osd-bar", "no");
    mpv_set_option_string(m_mpv, "osd-level", "0");
    mpv_set_option_string(m_mpv, "drag-and-drop", "no");
    mpv_set_option_string(m_mpv, "input-builtin-drag-and-drop", "no");
    mpv_set_option_string(m_mpv, "input-builtin-dragging", "no");
    mpv_set_option_string(m_mpv, "input-default-bindings", "no");
    mpv_set_option_string(m_mpv, "input-vo-keyboard", "no");
    mpv_set_option_string(m_mpv, "terminal", "no");
    mpv_set_option_string(m_mpv, "gapless-audio", "yes");
    mpv_set_option_string(m_mpv, "ytdl", "no");
    mpv_set_option_string(m_mpv, "audio-display", "no");
    mpv_set_option_string(m_mpv, "keep-open", "no");
    mpv_set_option_string(m_mpv, "network-timeout", "15");
    mpv_set_option_string(m_mpv, "cache", "yes");
    mpv_set_option_string(m_mpv, "demuxer-max-bytes", "20MiB");
    mpv_set_option_string(m_mpv, "demuxer-max-back-bytes", "8MiB");
    mpv_set_option_string(m_mpv, "stream-lavf-o", "reconnect=1,reconnect_streamed=1,reconnect_delay_max=5");
    if (qEnvironmentVariableIsSet("SSL_CERT_FILE")) {
        const QByteArray caFile = qgetenv("SSL_CERT_FILE");
        mpv_set_option_string(m_mpv, "tls-ca-file", caFile.constData());
    }
#ifdef Q_OS_WIN
    else {
        const QString bundledCa = QDir(QCoreApplication::applicationDirPath())
                                      .filePath(QStringLiteral("data/ca-bundle.crt"));
        if (QFileInfo::exists(bundledCa)) {
            const QByteArray caUtf8 = QDir::toNativeSeparators(bundledCa).toUtf8();
            mpv_set_option_string(m_mpv, "tls-ca-file", caUtf8.constData());
        }
    }
#endif

    if (mpv_initialize(m_mpv) < 0) {
        mpv_terminate_destroy(m_mpv);
        m_mpv = nullptr;
        return false;
    }

    mpv_request_log_messages(m_mpv, "warn");

    double vol = static_cast<double>(m_volume);
    mpv_set_property(m_mpv, "volume", MPV_FORMAT_DOUBLE, &vol);
    int muteFlag = m_muted ? 1 : 0;
    mpv_set_property(m_mpv, "mute", MPV_FORMAT_FLAG, &muteFlag);

    mpv_observe_property(m_mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "demuxer-cache-duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "core-idle", MPV_FORMAT_FLAG);
    mpv_observe_property(m_mpv, 0, "audio-codec-name", MPV_FORMAT_STRING);
    mpv_observe_property(m_mpv, 0, "audio-bitrate", MPV_FORMAT_INT64);

    mpv_set_wakeup_callback(m_mpv, &MpvController::wakeupCallback, this);
    applyAudioFilters();
    return true;
}

QVariantList MpvController::equalizerBandsVariant() const
{
    QVariantList out;
    out.reserve(m_eqBands.size());
    for (double g : m_eqBands) {
        out.append(g);
    }
    return out;
}

QList<double> MpvController::presetBands(const QString &presetName)
{
    if (presetName == QStringLiteral("Bass Boost")) {
        return {6.0, 5.0, 4.0, 2.0, 0.5, 0.0, 0.0, 0.0, 1.0, 1.0};
    }
    if (presetName == QStringLiteral("Rock")) {
        return {4.0, 3.0, 1.5, -1.0, -1.5, 0.5, 2.5, 3.5, 4.0, 4.0};
    }
    if (presetName == QStringLiteral("Electronic")) {
        return {5.0, 4.0, 2.0, 0.0, -1.5, 1.0, 2.0, 3.5, 4.5, 5.0};
    }
    if (presetName == QStringLiteral("Vocal")) {
        return {-2.0, -1.5, 0.0, 2.5, 4.0, 4.5, 3.5, 2.0, 0.0, -1.0};
    }
    return QList<double>(10, 0.0);
}

void MpvController::setLoading()
{
    m_state = PlaybackState::Loading;
    m_hasFile = false;
    m_position = 0.0;
    m_bufferedPosition = 0.0;
    emit playbackStateChanged();
    emit positionChanged();
    emit bufferedPositionChanged();
}

void MpvController::loadStream(const ResolvedStream &stream, double startSeconds)
{
    if (!initialize() || !stream.isValid()) {
        emit streamFailed(QStringLiteral("Invalid stream or mpv failed to initialize."));
        return;
    }

    m_lastMpvError.clear();
    m_expectingNewFile = true;
    m_activePlaylistEntryId = 0;
    m_hasFile = true;
    m_formatId = stream.formatId;
    m_audioCodec = stream.audioCodec;
    m_audioBitrateKbps = stream.audioBitrateKbps;
    m_currentLoudnessDb = stream.loudnessDb;
    m_lastEmittedPosition = -1.0;
    m_lastEmittedBufferedPosition = -1.0;
    emit streamInfoChanged();

    applyAudioFilters();

    int pauseFlag = 0;
    mpv_set_property(m_mpv, "pause", MPV_FORMAT_FLAG, &pauseFlag);

    QByteArray mainUrl = stream.audioUrl.toUtf8();

    // Build per-file options via MPV_FORMAT_NODE_MAP so URLs containing commas (e.g. fexp=a,b) never split options.
    struct OptStorage {
        QByteArray key;
        QByteArray value;
    };
    std::vector<OptStorage> opts;
    opts.reserve(4);

    opts.push_back({QByteArrayLiteral("vid"), QByteArrayLiteral("no")});

    const QString effectiveUa = !stream.userAgent.isEmpty()
                                    ? stream.userAgent
                                    : QStringLiteral("Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36");
    opts.push_back({QByteArrayLiteral("user-agent"), effectiveUa.toUtf8()});

    if (startSeconds > 0.5) {
        opts.push_back({QByteArrayLiteral("start"), QByteArray::number(startSeconds, 'f', 2)});
    }

    QString referrer;
    for (auto it = stream.httpHeaders.constBegin(); it != stream.httpHeaders.constEnd(); ++it) {
        if (it.key().compare(QStringLiteral("Referer"), Qt::CaseInsensitive) == 0) {
            referrer = it.value();
            break;
        }
        if (referrer.isEmpty() && it.key().compare(QStringLiteral("Origin"), Qt::CaseInsensitive) == 0) {
            referrer = it.value() + QLatin1Char('/');
        }
    }
    if (!referrer.isEmpty()) {
        opts.push_back({QByteArrayLiteral("referrer"), referrer.toUtf8()});
    }

    std::vector<char *> optKeys;
    std::vector<mpv_node> optValues;
    optKeys.reserve(opts.size());
    optValues.reserve(opts.size());
    for (auto &o : opts) {
        optKeys.push_back(o.key.data());
        mpv_node val{};
        val.format = MPV_FORMAT_STRING;
        val.u.string = o.value.data();
        optValues.push_back(val);
    }

    mpv_node_list optMapList{};
    optMapList.num = static_cast<int>(opts.size());
    optMapList.values = optValues.data();
    optMapList.keys = optKeys.data();

    QByteArray cmdName = QByteArrayLiteral("loadfile");
    QByteArray replaceFlag = QByteArrayLiteral("replace");

    std::array<mpv_node, 5> cmdArgs{};
    cmdArgs[0].format = MPV_FORMAT_STRING;
    cmdArgs[0].u.string = cmdName.data();
    cmdArgs[1].format = MPV_FORMAT_STRING;
    cmdArgs[1].u.string = mainUrl.data();
    cmdArgs[2].format = MPV_FORMAT_STRING;
    cmdArgs[2].u.string = replaceFlag.data();
    cmdArgs[3].format = MPV_FORMAT_INT64;
    cmdArgs[3].u.int64 = -1;
    cmdArgs[4].format = MPV_FORMAT_NODE_MAP;
    cmdArgs[4].u.list = &optMapList;

    mpv_node_list cmdList{};
    cmdList.num = static_cast<int>(cmdArgs.size());
    cmdList.values = cmdArgs.data();

    mpv_node cmdNode{};
    cmdNode.format = MPV_FORMAT_NODE_ARRAY;
    cmdNode.u.list = &cmdList;

    mpv_command_node_async(m_mpv, 0, &cmdNode);

    m_state = PlaybackState::Loading;
    emit playbackStateChanged();
}

void MpvController::play()
{
    if (m_state == PlaybackState::Stopped || !m_hasFile) {
        emit playRequestedWhenStopped();
        return;
    }
    if (!m_mpv) {
        return;
    }
    int flag = 0;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &flag);
}

void MpvController::pause()
{
    if (!m_mpv) {
        return;
    }
    int flag = 1;
    mpv_set_property_async(m_mpv, 0, "pause", MPV_FORMAT_FLAG, &flag);
}

void MpvController::togglePlayPause()
{
    if (m_state == PlaybackState::Playing) {
        pause();
    } else if (m_state == PlaybackState::Paused) {
        play();
    } else if (m_state == PlaybackState::Stopped) {
        emit playRequestedWhenStopped();
    }
}

void MpvController::stop()
{
    m_expectingNewFile = false;
    m_activePlaylistEntryId = 0;
    m_hasFile = false;
    m_state = PlaybackState::Stopped;
    m_position = 0.0;
    m_duration = 0.0;
    m_bufferedPosition = 0.0;
    m_lastEmittedPosition = -1.0;
    m_lastEmittedBufferedPosition = -1.0;
    if (m_mpv) {
        const char *cmd[] = {"stop", nullptr};
        mpv_command_async(m_mpv, 0, cmd);
    }
    emit playbackStateChanged();
    emit positionChanged();
    emit durationChanged();
    emit bufferedPositionChanged();
}

void MpvController::seek(double seconds)
{
    if (!m_mpv || !m_hasFile) {
        return;
    }
    const double clamped = qMax(0.0, seconds);
    const QByteArray posStr = QByteArray::number(clamped, 'f', 2);
    const char *cmd[] = {"seek", posStr.constData(), "absolute", nullptr};
    mpv_command_async(m_mpv, 0, cmd);
    if (!qFuzzyCompare(m_position + 1.0, clamped + 1.0)) {
        m_position = clamped;
        emit positionChanged();
    }
}

void MpvController::setVolume(int vol)
{
    const int clamped = qBound(0, vol, 100);
    if (m_volume == clamped) {
        return;
    }
    m_volume = clamped;
    KytMusicSettings::self()->setVolume(clamped);
    m_volumeSaveTimer.start();
    if (m_mpv) {
        double d = static_cast<double>(clamped);
        mpv_set_property_async(m_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &d);
    }
    emit volumeChanged();
}

void MpvController::setMuted(bool muted)
{
    if (m_muted == muted) {
        return;
    }
    m_muted = muted;
    KytMusicSettings::self()->setMuted(muted);
    KytMusicSettings::self()->save();
    if (m_mpv) {
        int flag = muted ? 1 : 0;
        mpv_set_property_async(m_mpv, 0, "mute", MPV_FORMAT_FLAG, &flag);
    }
    emit mutedChanged();
}

void MpvController::setEqualizerBand(int index, double gainDb)
{
    if (index < 0 || index >= m_eqBands.size()) {
        return;
    }
    m_eqBands[index] = qBound(-12.0, gainDb, 12.0);
    m_eqPreset = QStringLiteral("Custom");
    saveEqualizerSettings();
    applyAudioFilters();
    emit equalizerChanged();
}

void MpvController::applyEqualizerPreset(const QString &presetName)
{
    m_eqPreset = presetName;
    m_eqBands = presetBands(presetName);
    saveEqualizerSettings();
    applyAudioFilters();
    emit equalizerChanged();
}

void MpvController::setLoudnessNormalization(bool enabled)
{
    if (m_loudnessNorm == enabled) {
        return;
    }
    m_loudnessNorm = enabled;
    KytMusicSettings::self()->setLoudnessNormalization(enabled);
    KytMusicSettings::self()->save();
    applyAudioFilters();
    emit audioFiltersChanged();
}

void MpvController::saveEqualizerSettings() const
{
    QStringList parts;
    parts.reserve(10);
    for (double g : m_eqBands) {
        parts.append(QString::number(g, 'f', 1));
    }
    KytMusicSettings::self()->setEqualizerPreset(m_eqPreset);
    KytMusicSettings::self()->setEqualizerBands(parts.join(QLatin1Char(',')));
    KytMusicSettings::self()->save();
}

void MpvController::applyAudioFilters()
{
    if (!m_mpv) {
        return;
    }
    QStringList filters;
    for (int i = 0; i < 10; ++i) {
        if (qAbs(m_eqBands.at(i)) > 0.05) {
            filters.append(QStringLiteral("equalizer=f=%1:t=o:w=1:g=%2")
                               .arg(kEqFrequencies.at(i))
                               .arg(m_eqBands.at(i), 0, 'f', 2));
        }
    }
    if (m_loudnessNorm && qAbs(m_currentLoudnessDb) > 0.1) {
        // YouTube loudnessDb > 0 means track is louder than -14 LUFS target, so attenuate by -loudnessDb
        const double gain = qBound(-12.0, -m_currentLoudnessDb, 6.0);
        filters.append(QStringLiteral("volume=%1dB").arg(gain, 0, 'f', 2));
    }

    if (filters.isEmpty()) {
        mpv_set_property_string(m_mpv, "af", "");
    } else {
        const QByteArray af = QStringLiteral("lavfi=[%1]").arg(filters.join(QLatin1Char(','))).toUtf8();
        mpv_set_property_string(m_mpv, "af", af.constData());
    }
}

void MpvController::processEvents()
{
    m_wakeupPending.store(false, std::memory_order_release);
    while (m_mpv) {
        mpv_event *event = mpv_wait_event(m_mpv, 0);
        if (!event || event->event_id == MPV_EVENT_NONE) {
            break;
        }
        handleEvent(event);
    }
}

void MpvController::handleEvent(mpv_event *event)
{
    switch (event->event_id) {
    case MPV_EVENT_LOG_MESSAGE: {
        const auto *msg = static_cast<mpv_event_log_message *>(event->data);
        if (msg && msg->text) {
            const QString text = QString::fromUtf8(msg->text).trimmed();
            const bool isErrorLevel = (msg->log_level > MPV_LOG_LEVEL_NONE && msg->log_level <= MPV_LOG_LEVEL_ERROR);
            const bool isNetworkDetail = text.contains(QStringLiteral("HTTP error"), Qt::CaseInsensitive)
                                           || text.contains(QStringLiteral("403"))
                                           || text.contains(QStringLiteral("404"))
                                           || text.contains(QStringLiteral("timed out"), Qt::CaseInsensitive)
                                           || text.contains(QStringLiteral("TLS"), Qt::CaseSensitive)
                                           || text.contains(QStringLiteral("Failed to open"), Qt::CaseInsensitive);
            if (!text.isEmpty() && (isErrorLevel || isNetworkDetail)) {
                m_lastMpvError = text.left(200);
            }
        }
        break;
    }
    case MPV_EVENT_START_FILE: {
        const auto *startData = static_cast<mpv_event_start_file *>(event->data);
        if (startData) {
            m_activePlaylistEntryId = startData->playlist_entry_id;
        }
        m_expectingNewFile = false;
        break;
    }
    case MPV_EVENT_PROPERTY_CHANGE:
        handlePropertyChange(static_cast<mpv_event_property *>(event->data));
        break;
    case MPV_EVENT_FILE_LOADED:
        updatePlaybackState();
        break;
    case MPV_EVENT_END_FILE: {
        const auto *endData = static_cast<mpv_event_end_file *>(event->data);
        if (!endData) {
            break;
        }
        if (m_expectingNewFile
            || (m_activePlaylistEntryId != 0 && endData->playlist_entry_id != m_activePlaylistEntryId)) {
            break;
        }
        m_activePlaylistEntryId = 0;
        if (endData->reason == MPV_END_FILE_REASON_EOF) {
            m_hasFile = false;
            emit trackFinishedEof();
        } else if (endData->reason == MPV_END_FILE_REASON_ERROR) {
            m_hasFile = false;
            m_state = PlaybackState::Stopped;
            emit playbackStateChanged();
            QString reason = QString::fromUtf8(mpv_error_string(endData->error));
            if (!m_lastMpvError.isEmpty()) {
                reason = QStringLiteral("%1 (%2)").arg(reason, m_lastMpvError);
            }
            emit streamFailed(reason);
        }
        break;
    }
    default:
        break;
    }
}

void MpvController::handlePropertyChange(mpv_event_property *prop)
{
    if (!prop || !prop->data) {
        return;
    }
    const QByteArray name(prop->name);
    if (name == "time-pos" && prop->format == MPV_FORMAT_DOUBLE) {
        const double val = *static_cast<double *>(prop->data);
        m_position = val;
        if (m_lastEmittedPosition < 0.0
            || val <= 0.0
            || val < m_lastEmittedPosition
            || qAbs(val - m_lastEmittedPosition) >= 0.1) {
            m_lastEmittedPosition = val;
            emit positionChanged();
        }
    } else if (name == "duration" && prop->format == MPV_FORMAT_DOUBLE) {
        m_duration = *static_cast<double *>(prop->data);
        emit durationChanged();
    } else if (name == "demuxer-cache-duration" && prop->format == MPV_FORMAT_DOUBLE) {
        const double buf = m_position + *static_cast<double *>(prop->data);
        m_bufferedPosition = buf;
        if (m_lastEmittedBufferedPosition < 0.0
            || buf <= 0.0
            || qAbs(buf - m_lastEmittedBufferedPosition) >= 0.5) {
            m_lastEmittedBufferedPosition = buf;
            emit bufferedPositionChanged();
        }
    } else if (name == "pause" && prop->format == MPV_FORMAT_FLAG) {
        m_mpvPaused = (*static_cast<int *>(prop->data)) != 0;
        updatePlaybackState();
    } else if (name == "core-idle" && prop->format == MPV_FORMAT_FLAG) {
        m_coreIdle = (*static_cast<int *>(prop->data)) != 0;
        updatePlaybackState();
    } else if (name == "audio-codec-name" && prop->format == MPV_FORMAT_STRING) {
        m_audioCodec = QString::fromUtf8(*static_cast<char **>(prop->data));
        emit streamInfoChanged();
    } else if (name == "audio-bitrate" && prop->format == MPV_FORMAT_INT64) {
        m_audioBitrateKbps = static_cast<int>((*static_cast<int64_t *>(prop->data)) / 1000);
        emit streamInfoChanged();
    }
}

void MpvController::updatePlaybackState()
{
    PlaybackState nextState = m_state;
    if (!m_hasFile) {
        nextState = PlaybackState::Stopped;
    } else if (m_mpvPaused) {
        nextState = PlaybackState::Paused;
    } else if (m_coreIdle) {
        nextState = PlaybackState::Loading;
    } else {
        nextState = PlaybackState::Playing;
    }
    if (nextState != m_state) {
        m_state = nextState;
        emit playbackStateChanged();
    }
}

} // namespace KytMusic
