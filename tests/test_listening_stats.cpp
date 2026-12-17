#include "cache/CacheDatabase.h"
#include "desktop/Scrobbler.h"
#include "ytm/YtmTypes.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QTemporaryDir>
#include <QtTest>

using namespace KytMusic;

class TestListeningStats : public QObject
{
    Q_OBJECT

private slots:
    void testPlayEventsAggregationAcrossTimeframes()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        CacheDatabase db(tmp.path() + QStringLiteral("/stats.db"));
        QVERIFY(db.initialize());

        // Fixed reference timestamp: 2026-06-15T12:00:00Z
        const qint64 now = 1781524800LL;
        const qint64 day = 86400LL;

        auto makeEvent = [](const QString &vid,
                            const QString &title,
                            const QString &artist,
                            const QString &artistId,
                            const QString &album,
                            const QString &albumId,
                            int durSec,
                            int listenedSec,
                            qint64 playedAt) {
            PlayEventRecord ev;
            ev.videoId = vid;
            ev.title = title;
            ev.artist = artist;
            ev.artistBrowseId = artistId;
            ev.album = album;
            ev.albumBrowseId = albumId;
            ev.thumbnailUrl = QStringLiteral("https://example.com/") + vid + QStringLiteral(".jpg");
            ev.durationSeconds = durSec;
            ev.listenedSeconds = listenedSec;
            ev.playedAtEpoch = playedAt;
            return ev;
        };

        // Within 7 days (today and 2 days ago)
        const qint64 id1 = db.recordPlayEvent(makeEvent(
            QStringLiteral("v_i_wonder"), QStringLiteral("I Wonder"), QStringLiteral("Kanye West"),
            QStringLiteral("UC_ye"), QStringLiteral("Graduation"), QStringLiteral("MPREb_grad"),
            243, 180, now - 3600));
        QVERIFY(id1 > 0);
        // Updating monotonically grows listened_seconds, ignores smaller values
        QVERIFY(db.updatePlayEventListenedSeconds(id1, 240));
        QVERIFY(db.updatePlayEventListenedSeconds(id1, 100));

        QVERIFY(db.recordPlayEvent(makeEvent(
            QStringLiteral("v_i_wonder"), QStringLiteral("I Wonder"), QStringLiteral("Kanye West"),
            QStringLiteral("UC_ye"), QStringLiteral("Graduation"), QStringLiteral("MPREb_grad"),
            243, 200, now - 2 * day)) > 0);

        QVERIFY(db.recordPlayEvent(makeEvent(
            QStringLiteral("v_full_moon"), QStringLiteral("Full Moon Full Life"), QStringLiteral("Azumi Takahashi"),
            QStringLiteral("UC_azumi"), QStringLiteral("Persona 3 Reload OST"), QStringLiteral("MPREb_p3r"),
            294, 290, now - 5 * day)) > 0);

        // Older than 7 days, within 30 days (12 days ago)
        QVERIFY(db.recordPlayEvent(makeEvent(
            QStringLiteral("v_full_moon"), QStringLiteral("Full Moon Full Life"), QStringLiteral("Azumi Takahashi"),
            QStringLiteral("UC_azumi"), QStringLiteral("Persona 3 Reload OST"), QStringLiteral("MPREb_p3r"),
            294, 294, now - 12 * day)) > 0);
        QVERIFY(db.recordPlayEvent(makeEvent(
            QStringLiteral("v_homecoming"), QStringLiteral("Homecoming"), QStringLiteral("Kanye West"),
            QStringLiteral("UC_ye"), QStringLiteral("Graduation"), QStringLiteral("MPREb_grad"),
            203, 203, now - 12 * day)) > 0);

        // Older than 30 days (45 days ago)
        QVERIFY(db.recordPlayEvent(makeEvent(
            QStringLiteral("v_yellow"), QStringLiteral("Yellow"), QStringLiteral("Coldplay"),
            QStringLiteral("UC_coldplay"), QStringLiteral("Parachutes"), QStringLiteral("MPREb_parachutes"),
            266, 266, now - 45 * day)) > 0);

        // 1. 7d timeframe
        const ListeningStatsSummary s7 = db.queryListeningStats(QStringLiteral("7d"), 10, now);
        QCOMPARE(s7.totalPlays, 3);
        QCOMPARE(s7.totalListenedSeconds, qint64(240 + 200 + 290));
        QCOMPARE(s7.uniqueTracks, 2);
        QCOMPARE(s7.uniqueArtists, 2);
        QCOMPARE(s7.uniqueAlbums, 2);
        QCOMPARE(s7.dailyActivity.size(), 7);
        QCOMPARE(s7.dailyActivity.last().playCount, 1);
        QCOMPARE(s7.dailyActivity.last().totalListenedSeconds, qint64(240));
        QCOMPARE(s7.topTracks.size(), 2);
        QCOMPARE(s7.topTracks.first().videoId, QStringLiteral("v_i_wonder"));
        QCOMPARE(s7.topTracks.first().playCount, 2);
        QCOMPARE(s7.topTracks.first().totalListenedSeconds, qint64(440));
        QCOMPARE(s7.topArtists.first().artist, QStringLiteral("Kanye West"));
        QCOMPARE(s7.topArtists.first().artistBrowseId, QStringLiteral("UC_ye"));
        QCOMPARE(s7.topAlbums.first().album, QStringLiteral("Graduation"));
        QCOMPARE(s7.topAlbums.first().albumBrowseId, QStringLiteral("MPREb_grad"));

        // 2. 30d timeframe
        const ListeningStatsSummary s30 = db.queryListeningStats(QStringLiteral("30d"), 10, now);
        QCOMPARE(s30.totalPlays, 5);
        QCOMPARE(s30.totalListenedSeconds, qint64(240 + 200 + 290 + 294 + 203));
        QCOMPARE(s30.uniqueTracks, 3);
        QCOMPARE(s30.uniqueArtists, 2);
        QCOMPARE(s30.dailyActivity.size(), 14);
        QCOMPARE(s30.topArtists.first().artist, QStringLiteral("Kanye West"));
        QCOMPARE(s30.topArtists.first().playCount, 3);
        QCOMPARE(s30.topArtists.first().uniqueTracks, 2);
        QCOMPARE(s30.topAlbums.first().album, QStringLiteral("Graduation"));
        QCOMPARE(s30.topAlbums.first().playCount, 3);

        // 3. All-time timeframe
        const ListeningStatsSummary sAll = db.queryListeningStats(QStringLiteral("all"), 10, now);
        QCOMPARE(sAll.totalPlays, 6);
        QCOMPARE(sAll.totalListenedSeconds, qint64(240 + 200 + 290 + 294 + 203 + 266));
        QCOMPARE(sAll.uniqueTracks, 4);
        QCOMPARE(sAll.uniqueArtists, 3);
        QCOMPARE(sAll.uniqueAlbums, 3);
        QCOMPARE(sAll.dailyActivity.size(), 14);

        // 4. Clear stats
        QVERIFY(db.clearListeningStats());
        const ListeningStatsSummary sCleared = db.queryListeningStats(QStringLiteral("all"), 10, now);
        QCOMPARE(sCleared.totalPlays, 0);
        QCOMPARE(sCleared.totalListenedSeconds, qint64(0));
        QVERIFY(sCleared.topTracks.isEmpty());
    }

    void testScrobblerPayloadAndLastFmSignature()
    {
        TrackItem track;
        track.videoId = QStringLiteral("v_i_wonder");
        track.title = QStringLiteral("I Wonder");
        track.artists.append(ArtistRef{QStringLiteral("Kanye West"), QStringLiteral("UC_ye")});
        track.album = AlbumRef{QStringLiteral("Graduation"), QStringLiteral("MPREb_grad")};
        track.durationSeconds = 243;

        const QJsonObject nowPlaying = Scrobbler::buildListenBrainzPayload(track, true);
        QCOMPARE(nowPlaying.value(QStringLiteral("listen_type")).toString(), QStringLiteral("playing_now"));
        const QJsonObject npItem = nowPlaying.value(QStringLiteral("payload")).toArray().first().toObject();
        QVERIFY(!npItem.contains(QStringLiteral("listened_at")));
        const QJsonObject npMeta = npItem.value(QStringLiteral("track_metadata")).toObject();
        QCOMPARE(npMeta.value(QStringLiteral("artist_name")).toString(), QStringLiteral("Kanye West"));
        QCOMPARE(npMeta.value(QStringLiteral("track_name")).toString(), QStringLiteral("I Wonder"));
        QCOMPARE(npMeta.value(QStringLiteral("release_name")).toString(), QStringLiteral("Graduation"));
        QCOMPARE(npMeta.value(QStringLiteral("additional_info")).toObject().value(QStringLiteral("duration_ms")).toInt(), 243000);

        const QJsonObject single = Scrobbler::buildListenBrainzPayload(track, false, 1781524000LL);
        QCOMPARE(single.value(QStringLiteral("listen_type")).toString(), QStringLiteral("single"));
        QCOMPARE(single.value(QStringLiteral("payload")).toArray().first().toObject().value(QStringLiteral("listened_at")).toInteger(),
                 qint64(1781524000LL));

        // Verify Last.fm signature excludes "format" and concatenates sorted key+value pairs + secret
        QMap<QString, QString> params;
        params.insert(QStringLiteral("method"), QStringLiteral("track.scrobble"));
        params.insert(QStringLiteral("api_key"), QStringLiteral("TESTKEY"));
        params.insert(QStringLiteral("artist"), QStringLiteral("Kanye West"));
        params.insert(QStringLiteral("track"), QStringLiteral("I Wonder"));
        params.insert(QStringLiteral("timestamp"), QStringLiteral("1781524000"));
        params.insert(QStringLiteral("format"), QStringLiteral("json"));

        const QString expectedConcat = QStringLiteral(
            "api_keyTESTKEYartistKanye Westmethodtrack.scrobbletimestamp1781524000trackI WonderMYSECRET");
        const QString expectedMd5 = QString::fromLatin1(
            QCryptographicHash::hash(expectedConcat.toUtf8(), QCryptographicHash::Md5).toHex());
        QCOMPARE(Scrobbler::signLastFmParams(params, QStringLiteral("MYSECRET")), expectedMd5);
    }
};

QTEST_MAIN(TestListeningStats)
#include "test_listening_stats.moc"
