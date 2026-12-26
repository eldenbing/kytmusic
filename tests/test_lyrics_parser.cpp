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

    void testRejectsTvSizeAndSparseLyricsAndRanksAllCandidates()
    {
        const QJsonArray candidates{
            QJsonObject{
                {QStringLiteral("id"), 101},
                {QStringLiteral("trackName"), QStringLiteral("Cruel Angel's Thesis (TV Size)")},
                {QStringLiteral("artistName"), QStringLiteral("Yoko Takahashi")},
                {QStringLiteral("albumName"), QStringLiteral("Neon Genesis Evangelion (Opening)")},
                {QStringLiteral("duration"), 90},
                {QStringLiteral("syncedLyrics"), QStringLiteral("[00:05.00]Zankoku na tenshi\n[00:15.00]Short edit")},
            },
            QJsonObject{
                {QStringLiteral("id"), 102},
                {QStringLiteral("trackName"), QStringLiteral("Cruel Angel's Thesis")},
                {QStringLiteral("artistName"), QStringLiteral("Yoko Takahashi")},
                {QStringLiteral("duration"), 245},
                {QStringLiteral("syncedLyrics"), QStringLiteral("[00:05.00]Line 1\n[02:30.00]Huge 145s hole\n[02:40.00]Ends too early")},
            },
            QJsonObject{
                {QStringLiteral("id"), 103},
                {QStringLiteral("trackName"), QStringLiteral("Cruel Angel's Thesis")},
                {QStringLiteral("artistName"), QStringLiteral("Yoko Takahashi")},
                {QStringLiteral("albumName"), QStringLiteral("Neon Genesis Evangelion")},
                {QStringLiteral("duration"), 246},
                {QStringLiteral("syncedLyrics"),
                 QStringLiteral("[00:05.00]Line 1\n[00:25.00]Line 2\n[00:50.00]Line 3\n[01:20.00]Line 4\n"
                                "[01:55.00]Line 5\n[02:30.00]Line 6\n[03:05.00]Line 7\n[03:45.00]Line 8")},
            },
            // Duplicate id should be ignored
            QJsonObject{
                {QStringLiteral("id"), 103},
                {QStringLiteral("trackName"), QStringLiteral("Cruel Angel's Thesis")},
                {QStringLiteral("artistName"), QStringLiteral("Yoko Takahashi")},
                {QStringLiteral("duration"), 246},
                {QStringLiteral("syncedLyrics"), QStringLiteral("[00:05.00]Duplicate")},
            },
        };

        const QList<LyricsCandidate> ranked = LyricsParser::rankLrcLibResults(
            candidates, QStringLiteral("Cruel Angel's Thesis"), QStringLiteral("Yoko Takahashi"), 245);
        QCOMPARE(ranked.size(), 3);
        QCOMPARE(ranked.at(0).id, qint64(103));
        QCOMPARE(ranked.at(1).id, qint64(102));
        QCOMPARE(ranked.at(2).id, qint64(101));
        QVERIFY(ranked.at(0).score > ranked.at(1).score);
        QVERIFY(ranked.at(2).score < 0);

        const LyricsData best = LyricsParser::selectBestLrcLibResult(
            candidates, QStringLiteral("Cruel Angel's Thesis"), QStringLiteral("Yoko Takahashi"), 245);
        QVERIFY(best.synced);
        QCOMPARE(best.lines.size(), 8);
    }

    void testWrongArtistSyncedSpanishNeverAutoWins()
    {
        const QJsonArray wrongOnlyCandidates{
            QJsonObject{
                {QStringLiteral("id"), 201},
                {QStringLiteral("trackName"), QStringLiteral("Stay")},
                {QStringLiteral("artistName"), QStringLiteral("Otro Artista")},
                {QStringLiteral("albumName"), QStringLiteral("Álbum Latino")},
                {QStringLiteral("duration"), 141},
                {QStringLiteral("syncedLyrics"),
                 QStringLiteral("[00:05.00]¿Dónde estás ahora?\n[00:15.00]No sé qué pasó contigo\n"
                                "[00:30.00]¡Quédate conmigo esta noche!\n[00:50.00]Corazón perdido en la ciudad\n"
                                "[01:15.00]No puedo olvidarte jamás\n[01:45.00]Vuelve pronto a mí")},
            },
        };

        const QList<LyricsCandidate> rankedWrong = LyricsParser::rankLrcLibResults(
            wrongOnlyCandidates, QStringLiteral("Stay"), QStringLiteral("The Kid LAROI"), 141);
        QCOMPARE(rankedWrong.size(), 1);
        QVERIFY(!rankedWrong.first().artistMatched);
        QVERIFY(rankedWrong.first().score < 0);

        const LyricsData autoWrong = LyricsParser::selectBestLrcLibResult(
            wrongOnlyCandidates, QStringLiteral("Stay"), QStringLiteral("The Kid LAROI"), 141);
        QVERIFY(autoWrong.lines.isEmpty());

        const QJsonArray mixedCandidates{
            wrongOnlyCandidates.first(),
            QJsonObject{
                {QStringLiteral("id"), 202},
                {QStringLiteral("trackName"), QStringLiteral("Stay")},
                {QStringLiteral("artistName"), QStringLiteral("The Kid LAROI")},
                {QStringLiteral("duration"), 141},
                {QStringLiteral("plainLyrics"),
                 QStringLiteral("I do the same thing I told you that I never would\n"
                                "I told you I'd change even when I knew I never could")},
            },
        };

        const LyricsData autoMixed = LyricsParser::selectBestLrcLibResult(
            mixedCandidates, QStringLiteral("Stay"), QStringLiteral("The Kid LAROI"), 141);
        QVERIFY(!autoMixed.lines.isEmpty());
        QVERIFY(!autoMixed.synced);
        QVERIFY(autoMixed.lines.first().text.contains(QStringLiteral("I do the same thing")));

        const QJsonArray featuredCandidates{
            QJsonObject{
                {QStringLiteral("id"), 203},
                {QStringLiteral("trackName"), QStringLiteral("Stay (feat. Justin Bieber)")},
                {QStringLiteral("artistName"), QStringLiteral("The Kid LAROI")},
                {QStringLiteral("duration"), 141},
                {QStringLiteral("syncedLyrics"),
                 QStringLiteral("[00:05.00]Line 1\n[00:20.00]Line 2\n[00:40.00]Line 3\n"
                                "[01:05.00]Line 4\n[01:30.00]Line 5\n[01:55.00]Line 6")},
            },
        };

        const QList<LyricsCandidate> rankedFeat = LyricsParser::rankLrcLibResults(
            featuredCandidates, QStringLiteral("Stay"), QStringLiteral("Justin Bieber"), 141);
        QCOMPARE(rankedFeat.size(), 1);
        QVERIFY(rankedFeat.first().artistMatched);
        QVERIFY(rankedFeat.first().score > 0);
        const LyricsData autoFeat = LyricsParser::selectBestLrcLibResult(
            featuredCandidates, QStringLiteral("Stay"), QStringLiteral("Justin Bieber"), 141);
        QVERIFY(autoFeat.synced);
    }
};

QTEST_MAIN(TestLyricsParser)
#include "test_lyrics_parser.moc"
