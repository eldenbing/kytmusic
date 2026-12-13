#include "ytm/LyricsParser.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using namespace KytMusic;

class TestLyricsParser : public QObject
{
    Q_OBJECT

private slots:
    void testParseLrcAndBinaryLookup()
    {
        const QString lrc = QStringLiteral(
            "[ti:Test Track]\n"
            "[ar:Test Artist]\n"
            "[offset:500]\n"
            "[00:10.00]First line\n"
            "[00:15.25][00:30.500]Chorus line\n"
            "[00:20.00]Verse two\n");

        const LyricsData data = LyricsParser::parseLrc(lrc);
        QVERIFY(data.synced);
        QCOMPARE(data.lines.size(), 4);

        // Verify chronological sorting and +500ms offset
        QCOMPARE(data.lines.at(0).timeMs, 10500);
        QCOMPARE(data.lines.at(0).text, QStringLiteral("First line"));
        QCOMPARE(data.lines.at(1).timeMs, 15750);
        QCOMPARE(data.lines.at(1).text, QStringLiteral("Chorus line"));
        QCOMPARE(data.lines.at(2).timeMs, 20500);
        QCOMPARE(data.lines.at(2).text, QStringLiteral("Verse two"));
        QCOMPARE(data.lines.at(3).timeMs, 31000);
        QCOMPARE(data.lines.at(3).text, QStringLiteral("Chorus line"));

        QCOMPARE(LyricsParser::activeLineIndex(data.lines, 5000), -1);
        QCOMPARE(LyricsParser::activeLineIndex(data.lines, 10500), 0);
        QCOMPARE(LyricsParser::activeLineIndex(data.lines, 18000), 1);
        QCOMPARE(LyricsParser::activeLineIndex(data.lines, 35000), 3);
    }

    void testPlainLyricsFallback()
    {
        const LyricsData plain = LyricsParser::parsePlain(QStringLiteral("Line one\nLine two"));
        QVERIFY(!plain.synced);
        QCOMPARE(plain.lines.size(), 2);
        QCOMPARE(LyricsParser::activeLineIndex(plain.lines, 1000), -1);
    }

    void testNormalizeTrackTitleAndArtist()
    {
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("I Wonder (Official Audio)")),
                 QStringLiteral("I Wonder"));
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("Stronger [Official Music Video] (Explicit)")),
                 QStringLiteral("Stronger"));
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("Time (2011 Remastered) (Album Version)")),
                 QStringLiteral("Time"));
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("Good Life (feat. T-Pain)")),
                 QStringLiteral("Good Life"));
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("Runaway ft. Pusha T")),
                 QStringLiteral("Runaway"));
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("Flashing Lights - Official Video")),
                 QStringLiteral("Flashing Lights"));
        // Preserves meaningful version qualifiers when present in source title
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("I Wonder (Slowed + Reverb)")),
                 QStringLiteral("I Wonder (Slowed + Reverb)"));

        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("Kanye West - Topic")),
                 QStringLiteral("Kanye West"));
        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("Kanye West, Jay-Z")),
                 QStringLiteral("Kanye West"));
        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("Kanye West feat. Dwele")),
                 QStringLiteral("Kanye West"));
        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("Tyler, The Creator")),
                 QStringLiteral("Tyler, The Creator"));
        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("Simon & Garfunkel")),
                 QStringLiteral("Simon & Garfunkel"));
    }

    void testSelectBestLrcLibResultRanking()
    {
        // Case 1: Synced beats plain, non-remix/slowed beats slowed, closest duration wins
        const QJsonArray candidates{
            QJsonObject{
                {QStringLiteral("trackName"), QStringLiteral("I Wonder (Slowed + Reverb)")},
                {QStringLiteral("artistName"), QStringLiteral("Kanye West")},
                {QStringLiteral("duration"), 285},
                {QStringLiteral("syncedLyrics"), QStringLiteral("[00:01.00]Slowed wrong")},
            },
            QJsonObject{
                {QStringLiteral("trackName"), QStringLiteral("I Wonder")},
                {QStringLiteral("artistName"), QStringLiteral("Kanye West")},
                {QStringLiteral("albumName"), QStringLiteral("Graduation")},
                {QStringLiteral("duration"), 243},
                {QStringLiteral("plainLyrics"), QStringLiteral("Find your dreams come true")},
            },
            QJsonObject{
                {QStringLiteral("trackName"), QStringLiteral("I Wonder")},
                {QStringLiteral("artistName"), QStringLiteral("Kanye West")},
                {QStringLiteral("albumName"), QStringLiteral("Graduation")},
                {QStringLiteral("duration"), 243},
                {QStringLiteral("syncedLyrics"), QStringLiteral("[00:00.00]Find your dreams come true\n[00:04.42]And I wonder")},
            },
        };

        const LyricsData picked = LyricsParser::selectBestLrcLibResult(
            candidates, QStringLiteral("I Wonder (Official Audio)"), QStringLiteral("Kanye West - Topic"), 245);
        QVERIFY(picked.synced);
        QCOMPARE(picked.lines.size(), 2);
        QCOMPARE(picked.lines.at(1).text, QStringLiteral("And I wonder"));

        // Case 2: Unrelated tracks should be rejected
        const QJsonArray unrelated{
            QJsonObject{
                {QStringLiteral("trackName"), QStringLiteral("Totally Different Song")},
                {QStringLiteral("artistName"), QStringLiteral("Someone Else")},
                {QStringLiteral("duration"), 245},
                {QStringLiteral("syncedLyrics"), QStringLiteral("[00:01.00]Wrong")},
            },
        };
        const LyricsData emptyResult = LyricsParser::selectBestLrcLibResult(
            unrelated, QStringLiteral("I Wonder"), QStringLiteral("Kanye West"), 245);
        QVERIFY(emptyResult.lines.isEmpty());
    }

    void testTitleAndArtistNormalization()
    {
        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("Kanye West - Topic")),
                 QStringLiteral("Kanye West"));
        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("Kanye West – Topic")),
                 QStringLiteral("Kanye West"));
        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("KanyeWestVEVO")),
                 QStringLiteral("Kanye West"));
        QCOMPARE(LyricsParser::normalizeArtistName(QStringLiteral("Artist Official Channel")),
                 QStringLiteral("Artist"));

        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("Flashing Lights (Explicit Version)")),
                 QStringLiteral("Flashing Lights"));
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("Runaway [Clean Version]")),
                 QStringLiteral("Runaway"));
        QCOMPARE(LyricsParser::normalizeTrackTitle(QStringLiteral("Power (Audio Only) (With Lyrics)")),
                 QStringLiteral("Power"));
    }
};

QTEST_MAIN(TestLyricsParser)
#include "test_lyrics_parser.moc"
