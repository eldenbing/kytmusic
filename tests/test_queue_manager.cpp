#include "cache/CacheDatabase.h"
#include "player/QueueManager.h"

#include <QSet>
#include <QSignalSpy>
#include <QTest>

using namespace KytMusic;

class TestQueueManager : public QObject
{
    Q_OBJECT

private:
    static TrackItem makeTrack(const QString &id, const QString &title)
    {
        TrackItem t;
        t.videoId = id;
        t.title = title;
        t.artists.append(ArtistRef{QStringLiteral("Artist"), QStringLiteral("UC1")});
        t.durationSeconds = 180;
        return t;
    }

private slots:
    void testBasicPlaybackAndNavigation()
    {
        QueueManager q;
        q.playTracks({makeTrack("v1", "One"), makeTrack("v2", "Two"), makeTrack("v3", "Three")}, 1, "PL1");
        QCOMPARE(q.count(), 3);
        QCOMPARE(q.currentIndex(), 1);
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("v2"));

        // Previous when > 3s restarts current track instead of stepping back
        bool restartEmitted = false;
        connect(&q, &QueueManager::restartCurrentRequested, &q, [&]() { restartEmitted = true; });
        QVERIFY(q.stepPrevious(12.0));
        QVERIFY(restartEmitted);
        QCOMPARE(q.currentIndex(), 1);

        // Previous when <= 3s steps back
        QVERIFY(q.stepPrevious(1.5));
        QCOMPARE(q.currentIndex(), 0);

        // Play Next inserts right after current index
        q.playNext(makeTrack("vNext", "Next"));
        QCOMPARE(q.tracks().at(1).videoId, QStringLiteral("vNext"));

        // Next advances
        QVERIFY(q.advanceNext(false));
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("vNext"));
    }

    void testShuffleAndRepeatModes()
    {
        QueueManager q;
        q.playTracks({makeTrack("v1", "1"), makeTrack("v2", "2"), makeTrack("v3", "3"), makeTrack("v4", "4")}, 2);
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("v3"));

        // Enabling shuffle preserves played prefix (0..currentIndex) so Previous works
        q.setShuffle(true);
        QCOMPARE(q.currentIndex(), 2);
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("v3"));
        QCOMPARE(q.tracks().at(0).videoId, QStringLiteral("v1"));
        QCOMPARE(q.tracks().at(1).videoId, QStringLiteral("v2"));

        // Previous steps back cleanly even right after enabling shuffle
        QVERIFY(q.stepPrevious(1.0));
        QCOMPARE(q.currentIndex(), 1);
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("v2"));
        QVERIFY(q.advanceNext(false));
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("v3"));

        // Disabling shuffle restores original order and points to active track
        q.setShuffle(false);
        QCOMPARE(q.tracks().at(0).videoId, QStringLiteral("v1"));
        QCOMPARE(q.currentIndex(), 2);
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("v3"));

        // Repeat One restarts on EOF
        q.setRepeatMode(QueueManager::RepeatMode::One);
        bool restarted = false;
        connect(&q, &QueueManager::restartCurrentRequested, &q, [&]() { restarted = true; });
        QVERIFY(q.advanceNext(true));
        QVERIFY(restarted);
        QCOMPARE(q.currentIndex(), 2);

        // Repeat All wraps around at end
        q.setRepeatMode(QueueManager::RepeatMode::All);
        q.jumpTo(3);
        QVERIFY(q.advanceNext(true));
        QCOMPARE(q.currentIndex(), 0);
    }

    void testMoveRemoveAndSqlitePersistence()
    {
        CacheDatabase db(QStringLiteral(":memory:"));
        QVERIFY(db.initialize());

        {
            QueueManager q(&db);
            q.playTracks({makeTrack("a", "A"), makeTrack("b", "B"), makeTrack("c", "C")}, 0, "PL_TEST");
            q.move(2, 0);
            QCOMPARE(q.tracks().at(0).videoId, QStringLiteral("c"));
            QCOMPARE(q.currentIndex(), 1); // 'a' shifted from 0 to 1
            q.saveState(42.5);
        }

        QueueManager restored(&db);
        const double pos = restored.restoreState();
        QCOMPARE(pos, 42.5);
        QCOMPARE(restored.count(), 3);
        QCOMPARE(restored.currentIndex(), 1);
        QCOMPARE(restored.currentTrack().videoId, QStringLiteral("a"));
        QCOMPARE(restored.activePlaylistId(), QStringLiteral("PL_TEST"));
    }

    void testReplaceTrackAtAndVersionOverridePersistence()
    {
        CacheDatabase db(QStringLiteral(":memory:"));
        QVERIFY(db.initialize());

        QueueManager q(&db);
        TrackItem t1 = makeTrack(QStringLiteral("clean_vid"), QStringLiteral("Stronger"));
        TrackItem t2 = makeTrack(QStringLiteral("other_vid"), QStringLiteral("Homecoming"));
        q.playTracks({t1, t2}, 0, QStringLiteral("PL1"));
        q.setShuffle(true);
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("clean_vid"));

        TrackItem exp = makeTrack(QStringLiteral("exp_vid"), QStringLiteral("Stronger"));
        exp.isExplicit = true;
        exp.isVideo = false;
        QVERIFY(q.replaceTrackAt(q.currentIndex(), exp, false));
        QCOMPARE(q.currentTrack().videoId, QStringLiteral("exp_vid"));
        QVERIFY(q.currentTrack().isExplicit);

        // Unshuffling keeps replaced track in original list too
        q.setShuffle(false);
        QCOMPARE(q.tracks().at(0).videoId, QStringLiteral("exp_vid"));

        // Persist manual and auto version overrides in SQLite
        db.saveTrackVersionOverride(QStringLiteral("clean_vid"), exp, true);
        bool isManual = false;
        const auto fetched = db.trackVersionOverride(QStringLiteral("clean_vid"), &isManual);
        QVERIFY(fetched.has_value());
        QCOMPARE(fetched->videoId, QStringLiteral("exp_vid"));
        QVERIFY(isManual);

        // clearTrackVersionOverrides(true) clears only auto overrides, keeping manual overrides
        db.saveTrackVersionOverride(QStringLiteral("auto_src"), t2, false);
        db.clearTrackVersionOverrides(true);
        QVERIFY(!db.trackVersionOverride(QStringLiteral("auto_src")).has_value());
        QVERIFY(db.trackVersionOverride(QStringLiteral("clean_vid")).has_value());
    }

    void testTrueShuffleAndPlaylistLoopVsAutoplay()
    {
        QueueManager q;
        q.setLoopPlaylistInShuffle(true);

        QList<TrackItem> batch1;
        for (int i = 0; i < 15; ++i) {
            batch1.append(makeTrack(QStringLiteral("b1_%1").arg(i), QStringLiteral("Song %1").arg(i)));
        }

        // True shuffle picks a random first track instead of always pinning index 0
        QSet<QString> firstIds;
        for (int attempt = 0; attempt < 10; ++attempt) {
            q.playTracksShuffled(batch1, QStringLiteral("PL_SHUF"));
            QVERIFY(q.isShuffle());
            QCOMPARE(q.count(), 15);
            QCOMPARE(q.currentIndex(), 0);
            firstIds.insert(q.currentTrack().videoId);
        }
        QVERIFY(firstIds.size() > 1);

        // appendTracksShuffled preserves current playing track while mixing continuation pages
        const QString playingId = q.currentTrack().videoId;
        QList<TrackItem> batch2;
        for (int i = 0; i < 10; ++i) {
            batch2.append(makeTrack(QStringLiteral("b2_%1").arg(i), QStringLiteral("Extra %1").arg(i)));
        }
        q.appendTracksShuffled(batch2);
        QCOMPARE(q.count(), 25);
        QCOMPARE(q.currentIndex(), 0);
        QCOMPARE(q.currentTrack().videoId, playingId);
        QVERIFY(!q.isAutoplayRadioActive());

        // LoopPlaylistInShuffle keeps shuffle within playlist on EOF without emitting autoplay
        QSignalSpy autoplaySpy(&q, &QueueManager::needAutoplayContinuation);
        q.jumpTo(q.count() - 1);
        const QString lastId = q.currentTrack().videoId;
        QVERIFY(q.advanceNext(true));
        QCOMPARE(q.currentIndex(), 0);
        QCOMPARE(autoplaySpy.count(), 0);
        QVERIFY(!q.isAutoplayRadioActive());
        QVERIFY(q.currentTrack().videoId != lastId);

        // Previous immediately after a reshuffle loop wrap goes back to the previous track
        const QString wrappedId = q.currentTrack().videoId;
        QVERIFY(q.stepPrevious(1.0));
        QCOMPARE(q.currentTrack().videoId, lastId);
        QVERIFY(q.advanceNext(false));
        QCOMPARE(q.currentTrack().videoId, wrappedId);

        // Verify playTracksShuffled truly shuffles the full order (not just shifting the start index)
        {
            QueueManager shufQ;
            bool sawOrderChange = false;
            QStringList origIds;
            for (const auto &t : batch1) {
                origIds.append(t.videoId);
            }
            for (int attempt = 0; attempt < 5; ++attempt) {
                shufQ.playTracksShuffled(batch1, QStringLiteral("PL_SHUF"));
                const int startOffset = origIds.indexOf(shufQ.tracks().at(0).videoId);
                for (int i = 0; i < batch1.size(); ++i) {
                    const QString expectedCyclic = origIds.at((startOffset + i) % batch1.size());
                    if (shufQ.tracks().at(i).videoId != expectedCyclic) {
                        sawOrderChange = true;
                        break;
                    }
                }
                if (sawOrderChange) {
                    break;
                }
            }
            QVERIFY(sawOrderChange);
        }

        // Turning LoopPlaylistInShuffle off triggers autoplay on EOF and marks appended tracks as radio
        q.setLoopPlaylistInShuffle(false);
        q.jumpTo(q.count() - 1);
        QVERIFY(!q.advanceNext(true));
        QCOMPARE(autoplaySpy.count(), 1);

        const QList<TrackItem> radioTracks{
            makeTrack(QStringLiteral("rad_1"), QStringLiteral("Radio One")),
            makeTrack(QStringLiteral("rad_2"), QStringLiteral("Radio Two")),
        };
        q.appendAutoplayTracks(radioTracks);
        QCOMPARE(q.autoplayStartIndex(), 25);
        QVERIFY(!q.isAutoplayRadioActive()); // still on track 24
        QVERIFY(q.advanceNext(true));        // advances to index 25
        QCOMPARE(q.currentIndex(), 25);
        QVERIFY(q.isAutoplayRadioActive());

        // updateTrackRating emits currentTrackMetadataChanged, never currentTrackChanged
        QSignalSpy trackSpy(&q, &QueueManager::currentTrackChanged);
        QSignalSpy metaSpy(&q, &QueueManager::currentTrackMetadataChanged);
        const QString curRadioId = q.currentTrack().videoId;
        q.updateTrackRating(curRadioId, QStringLiteral("LIKE"));
        QCOMPARE(trackSpy.count(), 0);
        QCOMPARE(metaSpy.count(), 1);
        QCOMPARE(q.currentTrack().likeStatus, QStringLiteral("LIKE"));
    }
};

QTEST_MAIN(TestQueueManager)
#include "test_queue_manager.moc"
