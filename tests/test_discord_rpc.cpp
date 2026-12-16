#include "desktop/DiscordRpcController.h"

#include <QDataStream>
#include <QIODevice>
#include <QJsonObject>
#include <QTest>

using namespace KytMusic;

class TestDiscordRpc : public QObject
{
    Q_OBJECT

private slots:
    void testEncodeFrameHeaderAndPayload()
    {
        const QByteArray body = R"({"v":1,"client_id":"123"})";
        const QByteArray frame = DiscordRpcController::encodeFrame(0, body);
        QCOMPARE(frame.size(), 8 + body.size());

        QDataStream ds(frame);
        ds.setByteOrder(QDataStream::LittleEndian);
        quint32 op = 99;
        quint32 len = 0;
        ds >> op >> len;
        QCOMPARE(op, quint32(0));
        QCOMPARE(len, static_cast<quint32>(body.size()));
        QCOMPARE(frame.mid(8), body);
    }

    void testBuildSetActivityPlayingAndCleared()
    {
        TrackItem track;
        track.videoId = QStringLiteral("abc123");
        track.title = QStringLiteral("N");
        track.artists = {ArtistRef{QStringLiteral("Artist One"), QString()}};
        track.album = AlbumRef{QStringLiteral("Album Name"), QString()};
        track.durationSeconds = 210;
        track.thumbnailUrl = QStringLiteral("https://lh3.googleusercontent.com/cover=w120-h120-l90-rj");

        const QJsonObject playingPayload = DiscordRpcController::buildSetActivityPayload(
            track, true, 42.2, 210.0, 1700000100, QStringLiteral("nonce-1"), 4242);
        QCOMPARE(playingPayload.value(QStringLiteral("cmd")).toString(), QStringLiteral("SET_ACTIVITY"));
        QCOMPARE(playingPayload.value(QStringLiteral("nonce")).toString(), QStringLiteral("nonce-1"));

        const QJsonObject args = playingPayload.value(QStringLiteral("args")).toObject();
        QCOMPARE(args.value(QStringLiteral("pid")).toInteger(), qint64(4242));

        const QJsonObject activity = args.value(QStringLiteral("activity")).toObject();
        QCOMPARE(activity.value(QStringLiteral("type")).toInt(), 2);
        QVERIFY(activity.value(QStringLiteral("details")).toString().size() >= 2);
        QCOMPARE(activity.value(QStringLiteral("state")).toString(), QStringLiteral("Artist One"));

        const QJsonObject assets = activity.value(QStringLiteral("assets")).toObject();
        QCOMPARE(assets.value(QStringLiteral("large_text")).toString(), QStringLiteral("Album Name"));
        QVERIFY(assets.value(QStringLiteral("large_image")).toString().contains(QStringLiteral("=w544-h544")));

        const QJsonObject ts = activity.value(QStringLiteral("timestamps")).toObject();
        QCOMPARE(ts.value(QStringLiteral("start")).toInteger(), qint64(1700000100 - 42));
        QCOMPARE(ts.value(QStringLiteral("end")).toInteger(), qint64(1700000100 - 42 + 210));

        const QJsonObject pausedPayload = DiscordRpcController::buildSetActivityPayload(
            track, false, 42.2, 210.0, 1700000100, QStringLiteral("nonce-2"), 4242);
        QVERIFY(pausedPayload.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).isNull());
    }

    void testCandidateSocketPathsOrder()
    {
        const QStringList paths = DiscordRpcController::candidateSocketPaths(
            QStringLiteral("/run/user/1000"), QStringLiteral("/tmp"));
#ifdef Q_OS_WIN
        QCOMPARE(paths.size(), 10);
        QCOMPARE(paths.first(), QStringLiteral(R"(\\.\pipe\discord-ipc-0)"));
#else
        QCOMPARE(paths.size(), 50);
        QCOMPARE(paths.at(0), QStringLiteral("/run/user/1000/discord-ipc-0"));
        QCOMPARE(paths.at(10), QStringLiteral("/run/user/1000/app/dev.vencord.Vesktop/discord-ipc-0"));
        QCOMPARE(paths.at(20), QStringLiteral("/run/user/1000/app/com.discordapp.Discord/discord-ipc-0"));
        QCOMPARE(paths.at(30), QStringLiteral("/run/user/1000/snap.discord/discord-ipc-0"));
        QCOMPARE(paths.at(40), QStringLiteral("/tmp/discord-ipc-0"));
#endif
    }
};

QTEST_MAIN(TestDiscordRpc)
#include "test_discord_rpc.moc"
