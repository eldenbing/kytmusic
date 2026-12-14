#include "auth/AuthManager.h"
#include "player/StreamResolver.h"

#include <QTest>

using namespace KytMusic;

class TestStreamResolver : public QObject
{
    Q_OBJECT

private slots:
    void testDirectIosProducerAudio()
    {
        const QByteArray json =
            "{"
            "  \"format_id\": \"140\","
            "  \"url\": \"https://rr1.googlevideo.com/videoplayback?id=abc&fexp=1,2\","
            "  \"acodec\": \"mp4a.40.2\","
            "  \"abr\": 129.5,"
            "  \"loudness\": -3.2,"
            "  \"available_at\": 1700000000,"
            "  \"http_headers\": {\"User-Agent\": \"com.google.ios.youtubeproducer/0.147.945\", \"Accept\": \"*/*\"}"
            "}";

        const ResolvedStream s = StreamResolver::parseYtDlpJson(json, QStringLiteral("fHI8X4OXluQ"), 1700000010);
        QVERIFY(s.isValid());
        QCOMPARE(s.formatId, QStringLiteral("140"));
        QCOMPARE(s.audioUrl, QStringLiteral("https://rr1.googlevideo.com/videoplayback?id=abc&fexp=1,2"));
        QCOMPARE(s.audioCodec, QStringLiteral("mp4a.40.2"));
        QCOMPARE(s.audioBitrateKbps, 130);
        QCOMPARE(s.userAgent, QStringLiteral("com.google.ios.youtubeproducer/0.147.945"));
        QCOMPARE(s.httpHeaders.value(QStringLiteral("Accept")), QStringLiteral("*/*"));
        QCOMPARE(s.availableAtEpoch, qint64(1700000000));
        QCOMPARE(s.loudnessDb, -3.2);
    }

    void testRequestedFormatsExtractsAudioWithCommas()
    {
        const QByteArray json =
            "{"
            "  \"loudness\": -1.5,"
            "  \"requested_formats\": ["
            "    {"
            "      \"format_id\": \"137\","
            "      \"vcodec\": \"avc1.640028\","
            "      \"acodec\": \"none\","
            "      \"height\": 1080,"
            "      \"url\": \"https://rr1.googlevideo.com/videoplayback?itag=137&fexp=51,52\","
            "      \"http_headers\": {\"User-Agent\": \"TestUA/1.0\"}"
            "    },"
            "    {"
            "      \"format_id\": \"140\","
            "      \"vcodec\": \"none\","
            "      \"acodec\": \"mp4a.40.2\","
            "      \"abr\": 128.4,"
            "      \"url\": \"https://rr1.googlevideo.com/videoplayback?itag=140&fexp=51565115,52\","
            "      \"http_headers\": {\"User-Agent\": \"TestUA/1.0\"}"
            "    }"
            "  ]"
            "}";

        const ResolvedStream s = StreamResolver::parseYtDlpJson(json, QStringLiteral("4NRXx6U8ABQ"), 1700000000);
        QVERIFY(s.isValid());
        QCOMPARE(s.formatId, QStringLiteral("140"));
        QCOMPARE(s.audioCodec, QStringLiteral("mp4a.40.2"));
        QCOMPARE(s.audioBitrateKbps, 128);
        QVERIFY(s.audioUrl.contains(QStringLiteral("fexp=51565115,52")));
        QCOMPARE(s.userAgent, QStringLiteral("TestUA/1.0"));
    }

    void testHybridFormatsSkipsAdDelayedFormatForInstantAudio()
    {
        const qint64 now = 1700000100;
        const QByteArray json = QByteArray(
            "{"
            "  \"formats\": ["
            "    {"
            "      \"format_id\": \"93\","
            "      \"protocol\": \"m3u8_native\","
            "      \"vcodec\": \"avc1.4D401E\","
            "      \"acodec\": \"mp4a.40.2\","
            "      \"height\": 360,"
            "      \"tbr\": 216.0,"
            "      \"available_at\": %1,"
            "      \"url\": \"https://manifest.googlevideo.com/93.m3u8\","
            "      \"http_headers\": {\"User-Agent\": \"Mozilla/5.0 Web\"}"
            "    },"
            "    {"
            "      \"format_id\": \"18\","
            "      \"protocol\": \"https\","
            "      \"vcodec\": \"avc1.42001E\","
            "      \"acodec\": \"mp4a.40.2\","
            "      \"height\": 360,"
            "      \"tbr\": 108.0,"
            "      \"available_at\": %1,"
            "      \"url\": \"https://rr2.googlevideo.com/18.mp4\","
            "      \"http_headers\": {\"User-Agent\": \"Mozilla/5.0 Web\"}"
            "    },"
            "    {"
            "      \"format_id\": \"96\","
            "      \"protocol\": \"m3u8_native\","
            "      \"vcodec\": \"avc1.640028\","
            "      \"acodec\": \"mp4a.40.2\","
            "      \"height\": 1080,"
            "      \"tbr\": 1229.0,"
            "      \"available_at\": %1,"
            "      \"url\": \"https://manifest.googlevideo.com/96.m3u8\","
            "      \"http_headers\": {\"User-Agent\": \"Mozilla/5.0 Web\"}"
            "    },"
            "    {"
            "      \"format_id\": \"251\","
            "      \"protocol\": \"https\","
            "      \"vcodec\": \"none\","
            "      \"acodec\": \"opus\","
            "      \"abr\": 131.6,"
            "      \"available_at\": %2,"
            "      \"url\": \"https://rr3.googlevideo.com/251.webm\","
            "      \"http_headers\": {\"User-Agent\": \"Cobalt/Version\"}"
            "    }"
            "  ]"
            "}")
            .replace("%1", QByteArray::number(now - 1))
            .replace("%2", QByteArray::number(now + 6));

        const ResolvedStream audio = StreamResolver::parseYtDlpJson(json, QStringLiteral("vid1"), now, QStringLiteral("high"));
        QVERIFY(audio.isValid());
        QCOMPARE(audio.formatId, QStringLiteral("18"));
        QCOMPARE(audio.audioUrl, QStringLiteral("https://rr2.googlevideo.com/18.mp4"));
        QVERIFY(audio.availableAtEpoch <= now);
        QCOMPARE(audio.userAgent, QStringLiteral("Mozilla/5.0 Web"));
    }

    void testHybridFormatsPicksOpusWhenReadyNow()
    {
        const qint64 now = 1700000100;
        const QByteArray json = QByteArray(
            "{"
            "  \"formats\": ["
            "    {"
            "      \"format_id\": \"18\","
            "      \"protocol\": \"https\","
            "      \"vcodec\": \"avc1.42001E\","
            "      \"acodec\": \"mp4a.40.2\","
            "      \"height\": 360,"
            "      \"available_at\": %1,"
            "      \"url\": \"https://rr2.googlevideo.com/18.mp4\","
            "      \"http_headers\": {\"User-Agent\": \"Mozilla/5.0 Web\"}"
            "    },"
            "    {"
            "      \"format_id\": \"251\","
            "      \"protocol\": \"https\","
            "      \"vcodec\": \"none\","
            "      \"acodec\": \"opus\","
            "      \"abr\": 131.6,"
            "      \"available_at\": %1,"
            "      \"url\": \"https://rr3.googlevideo.com/251.webm\","
            "      \"http_headers\": {\"User-Agent\": \"Cobalt/Version\"}"
            "    }"
            "  ]"
            "}")
            .replace("%1", QByteArray::number(now));

        const ResolvedStream audio = StreamResolver::parseYtDlpJson(json, QStringLiteral("vid2"), now, QStringLiteral("high"));
        QVERIFY(audio.isValid());
        QCOMPARE(audio.formatId, QStringLiteral("251"));
        QCOMPARE(audio.audioCodec, QStringLiteral("opus"));
        QCOMPARE(audio.audioBitrateKbps, 132);
        QCOMPARE(audio.userAgent, QStringLiteral("Cobalt/Version"));
    }

    void testHybridFormatsPreservesAvailableAtWhenAllDelayed()
    {
        const qint64 now = 1700000100;
        const qint64 avail = now + 8;
        const QByteArray json = QByteArray(
            "{"
            "  \"formats\": ["
            "    {"
            "      \"format_id\": \"251\","
            "      \"protocol\": \"https\","
            "      \"vcodec\": \"none\","
            "      \"acodec\": \"opus\","
            "      \"abr\": 130.0,"
            "      \"available_at\": %1,"
            "      \"url\": \"https://rr3.googlevideo.com/251.webm\""
            "    }"
            "  ]"
            "}")
            .replace("%1", QByteArray::number(avail));

        const ResolvedStream audio = StreamResolver::parseYtDlpJson(json, QStringLiteral("vid3"), now);
        QVERIFY(audio.isValid());
        QCOMPARE(audio.formatId, QStringLiteral("251"));
        QCOMPARE(audio.availableAtEpoch, avail);
    }

    void testBuildArgsOmitsCookiesInAnonymousMode()
    {
        AuthManager auth;
        AccountSecrets secrets;
        secrets.cookieHeader = QStringLiteral("SAPISID=abc; SID=def");
        secrets.sapisid = QStringLiteral("abc");
        auth.setTestSessionState(QStringLiteral("Brave"), secrets, QStringLiteral("/tmp/test-anon-cookies.txt"));

        StreamResolver resolver(&auth);
        const QStringList signedInTier1 = resolver.buildYtDlpArgs(
            QStringLiteral("fHI8X4OXluQ"), static_cast<int>(StreamResolver::ResolveTier::AuthedHybrid));
        QVERIFY(signedInTier1.contains(QStringLiteral("--cookies")));
        QVERIFY(signedInTier1.contains(QStringLiteral("/tmp/test-anon-cookies.txt")));

        auth.setAnonymousMode(true);
        const QStringList anonTier1 = resolver.buildYtDlpArgs(
            QStringLiteral("fHI8X4OXluQ"), static_cast<int>(StreamResolver::ResolveTier::AuthedHybrid));
        const QStringList anonTier2 = resolver.buildYtDlpArgs(
            QStringLiteral("fHI8X4OXluQ"), static_cast<int>(StreamResolver::ResolveTier::AuthedDefault));
        QVERIFY(!anonTier1.contains(QStringLiteral("--cookies")));
        QVERIFY(!anonTier1.contains(QStringLiteral("--cookies-from-browser")));
        QVERIFY(!anonTier2.contains(QStringLiteral("--cookies")));
        QVERIFY(!anonTier2.contains(QStringLiteral("--cookies-from-browser")));

        auth.setAnonymousMode(false);
        const QStringList restoredTier1 = resolver.buildYtDlpArgs(
            QStringLiteral("fHI8X4OXluQ"), static_cast<int>(StreamResolver::ResolveTier::AuthedHybrid));
        QVERIFY(restoredTier1.contains(QStringLiteral("--cookies")));
    }

    void testBuildArgsOptimizationFlags()
    {
        AuthManager auth;
        StreamResolver resolver(&auth);
        for (int tier = 0; tier <= 2; ++tier) {
            const QStringList args = resolver.buildYtDlpArgs(QStringLiteral("fHI8X4OXluQ"), tier);
            QVERIFY(args.contains(QStringLiteral("--no-cache-dir")));
            const int timeoutIdx = args.indexOf(QStringLiteral("--socket-timeout"));
            QVERIFY(timeoutIdx >= 0);
            QVERIFY(timeoutIdx + 1 < args.size());
            QCOMPARE(args.at(timeoutIdx + 1), QStringLiteral("10"));
        }
    }

    void testParsesTopicDescriptionCreditsFromYtDlpJson()
    {
        const QByteArray json =
            "{"
            "  \"format_id\": \"251\","
            "  \"url\": \"https://rr3.googlevideo.com/251.webm\","
            "  \"acodec\": \"opus\","
            "  \"abr\": 132.0,"
            "  \"track\": \"Yellow\","
            "  \"artist\": \"Coldplay\","
            "  \"album\": \"Parachutes\","
            "  \"uploader\": \"Coldplay - Topic\","
            "  \"release_date\": \"20000710\","
            "  \"description\": \"Provided to YouTube by Parlophone UK\\n\\nReleased on: 2000-07-10\\nProducer: Ken Nelson\\nComposer: Chris Martin\\nAuto-generated by YouTube.\""
            "}";

        const ResolvedStream s = StreamResolver::parseYtDlpJson(json, QStringLiteral("9qnqYL0eNNI"), 1700000010);
        QVERIFY(s.isValid());
        QCOMPARE(s.credits.title, QStringLiteral("Yellow"));
        QCOMPARE(s.credits.source, QStringLiteral("YouTube Topic Credits"));
        QVERIFY(!s.credits.isEmpty());
        QCOMPARE(s.credits.entries.at(0), TrackCredit({QStringLiteral("Source / Label"), QStringLiteral("Parlophone UK")}));
        QCOMPARE(s.credits.entries.at(1), TrackCredit({QStringLiteral("Release Date"), QStringLiteral("2000-07-10")}));
        QCOMPARE(s.credits.entries.at(2), TrackCredit({QStringLiteral("Produced by"), QStringLiteral("Ken Nelson")}));
        QCOMPARE(s.credits.entries.at(3), TrackCredit({QStringLiteral("Written by"), QStringLiteral("Chris Martin")}));
        QCOMPARE(s.credits.entries.at(4), TrackCredit({QStringLiteral("Performed by"), QStringLiteral("Coldplay")}));
        QCOMPARE(s.credits.entries.at(5), TrackCredit({QStringLiteral("Album"), QStringLiteral("Parachutes")}));
    }
};

QTEST_MAIN(TestStreamResolver)
#include "test_stream_resolver.moc"
