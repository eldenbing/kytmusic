#include "desktop/MprisController.h"

#include <QDBusObjectPath>
#include <QTest>

using namespace KytMusic;

class TestMprisMetadata : public QObject
{
    Q_OBJECT

private slots:
    void testMetadataMapping()
    {
        TrackItem track;
        track.videoId = QStringLiteral("dQw4w9WgXcQ");
        track.title = QStringLiteral("Never Gonna Give You Up");
        track.artists = {ArtistRef{QStringLiteral("Rick Astley"), QStringLiteral("UCrick")}};
        track.album = AlbumRef{QStringLiteral("Whenever You Need Somebody"), QStringLiteral("MPREb_rick")};
        track.durationSeconds = 213;
        track.thumbnailUrl = QStringLiteral("https://example.com/thumb.jpg");

        const QVariantMap map = MprisController::buildMetadataMap(track, QStringLiteral("/tmp/art.img"));
        QCOMPARE(map.value(QStringLiteral("xesam:title")).toString(), QStringLiteral("Never Gonna Give You Up"));
        QCOMPARE(map.value(QStringLiteral("xesam:artist")).toStringList(), QStringList{QStringLiteral("Rick Astley")});
        QCOMPARE(map.value(QStringLiteral("xesam:album")).toString(), QStringLiteral("Whenever You Need Somebody"));
        QCOMPARE(map.value(QStringLiteral("mpris:length")).toLongLong(), 213000000LL);
        QCOMPARE(map.value(QStringLiteral("mpris:artUrl")).toString(), QStringLiteral("file:///tmp/art.img"));
        QCOMPARE(map.value(QStringLiteral("xesam:url")).toString(),
                 QStringLiteral("https://music.youtube.com/watch?v=dQw4w9WgXcQ"));

        const auto path = map.value(QStringLiteral("mpris:trackid")).value<QDBusObjectPath>();
        QCOMPARE(path.path(), QStringLiteral("/org/kde/kytmusic/Track/dQw4w9WgXcQ"));
    }

    void testStatusStrings()
    {
        QCOMPARE(MprisController::playbackStatusString(MpvController::PlaybackState::Playing), QStringLiteral("Playing"));
        QCOMPARE(MprisController::playbackStatusString(MpvController::PlaybackState::Loading), QStringLiteral("Playing"));
        QCOMPARE(MprisController::playbackStatusString(MpvController::PlaybackState::Paused), QStringLiteral("Paused"));
        QCOMPARE(MprisController::playbackStatusString(MpvController::PlaybackState::Stopped), QStringLiteral("Stopped"));

        QCOMPARE(MprisController::loopStatusString(QueueManager::RepeatMode::Off), QStringLiteral("None"));
        QCOMPARE(MprisController::loopStatusString(QueueManager::RepeatMode::All), QStringLiteral("Playlist"));
        QCOMPARE(MprisController::loopStatusString(QueueManager::RepeatMode::One), QStringLiteral("Track"));
    }
};

QTEST_MAIN(TestMprisMetadata)
#include "test_mpris_metadata.moc"
