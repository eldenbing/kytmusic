#include "cache/CacheDatabase.h"
#include "models/TrackListModel.h"
#include "ytm/DiscoveryHelper.h"

#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

using namespace KytMusic;

class TestDiscoveryAndPins : public QObject
{
    Q_OBJECT

private slots:
    void pinnedPlaylistsCrudAndOrdering()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        CacheDatabase db(tmp.path() + QStringLiteral("/test.db"));
        QVERIFY(db.initialize());

        QVERIFY(!db.isPlaylistPinned(QStringLiteral("VLPL1")));
        QVERIFY(db.pinnedPlaylists().isEmpty());

        PinnedPlaylist p1;
        p1.browseId = QStringLiteral("VLPL1");
        p1.playlistId = QStringLiteral("PL1");
        p1.title = QStringLiteral("Late Night Mix");
        p1.subtitle = QStringLiteral("Curated");
        p1.thumbnailUrl = QStringLiteral("https://example.com/1.jpg");
        p1.pinnedAt = 1000;
        QVERIFY(db.pinPlaylist(p1));

        PinnedPlaylist p2;
        p2.browseId = QStringLiteral("VLPL2");
        p2.playlistId = QStringLiteral("PL2");
        p2.title = QStringLiteral("Workout Hits");
        p2.subtitle = QStringLiteral("Energetic");
        p2.thumbnailUrl = QStringLiteral("https://example.com/2.jpg");
        p2.pinnedAt = 2000;
        QVERIFY(db.pinPlaylist(p2));

        QVERIFY(db.isPlaylistPinned(QStringLiteral("VLPL1")));
        QVERIFY(db.isPlaylistPinned(QStringLiteral("VLPL2")));

        const QList<PinnedPlaylist> all = db.pinnedPlaylists();
        QCOMPARE(all.size(), 2);
        QCOMPARE(all.at(0).browseId, QStringLiteral("VLPL2"));
        QCOMPARE(all.at(1).browseId, QStringLiteral("VLPL1"));
        QCOMPARE(all.at(1).title, QStringLiteral("Late Night Mix"));

        QVERIFY(db.unpinPlaylist(QStringLiteral("VLPL1")));
        QVERIFY(!db.isPlaylistPinned(QStringLiteral("VLPL1")));
        QCOMPARE(db.pinnedPlaylists().size(), 1);
    }

    void generatePureRandomQueryReturnsDiverseQueries()
    {
        QRandomGenerator rng(42);
        QSet<QString> seen;
        for (int i = 0; i < 10; ++i) {
            const auto q = DiscoveryHelper::generatePureRandomQuery(&rng);
            QVERIFY(!q.query.trimmed().isEmpty());
            QVERIFY(!q.displayLabel.trimmed().isEmpty());
            seen.insert(q.query);
        }
        QVERIFY(seen.size() >= 5);
    }

    void filterUnheardCandidatesExcludesSavedLikedAndHistory()
    {
        TrackItem savedById;
        savedById.videoId = QStringLiteral("vid_saved");
        savedById.title = QStringLiteral("Already Saved");
        savedById.artists = {ArtistRef{QStringLiteral("Artist A"), QStringLiteral("UC1")}};

        TrackItem duplicateByTitleArtist;
        duplicateByTitleArtist.videoId = QStringLiteral("vid_alt_video_id");
        duplicateByTitleArtist.title = QStringLiteral("Known Song (Official Audio)");
        duplicateByTitleArtist.artists = {ArtistRef{QStringLiteral("Artist B - Topic"), QStringLiteral("UC2")}};

        TrackItem alreadyLiked;
        alreadyLiked.videoId = QStringLiteral("vid_liked");
        alreadyLiked.title = QStringLiteral("Liked Song");
        alreadyLiked.artists = {ArtistRef{QStringLiteral("Artist C"), QStringLiteral("UC3")}};
        alreadyLiked.likeStatus = QStringLiteral("LIKE");

        TrackItem freshTrack;
        freshTrack.videoId = QStringLiteral("vid_fresh");
        freshTrack.title = QStringLiteral("Brand New Discovery");
        freshTrack.artists = {ArtistRef{QStringLiteral("Artist D"), QStringLiteral("UC4")}};

        TrackItem freshDuplicate;
        freshDuplicate.videoId = QStringLiteral("vid_fresh_2");
        freshDuplicate.title = QStringLiteral("Brand New Discovery (Explicit)");
        freshDuplicate.artists = {ArtistRef{QStringLiteral("Artist D"), QStringLiteral("UC4")}};

        TrackItem historyMatch;
        historyMatch.title = QStringLiteral("Known Song");
        historyMatch.artists = {ArtistRef{QStringLiteral("Artist B"), QStringLiteral("UC2")}};

        const QSet<QString> knownIds{QStringLiteral("vid_saved")};
        const QSet<QString> knownKeys{DiscoveryHelper::normalizedTrackKey(historyMatch)};

        const QList<TrackItem> filtered = DiscoveryHelper::filterUnheardCandidates(
            {savedById, duplicateByTitleArtist, alreadyLiked, freshTrack, freshDuplicate},
            knownIds,
            knownKeys);

        QCOMPARE(filtered.size(), 1);
        QCOMPARE(filtered.first().videoId, QStringLiteral("vid_fresh"));
    }

    void trackListModelPrependDeduplicatesAndCaps()
    {
        TrackListModel model;
        TrackItem t1;
        t1.videoId = QStringLiteral("v1");
        t1.title = QStringLiteral("First");
        TrackItem t2;
        t2.videoId = QStringLiteral("v2");
        t2.title = QStringLiteral("Second");
        TrackItem t3;
        t3.videoId = QStringLiteral("v3");
        t3.title = QStringLiteral("Third");

        model.prependTrack(t1, 2);
        model.prependTrack(t2, 2);
        model.prependTrack(t1, 2); // moves v1 back to top
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v1"));
        QCOMPARE(model.tracks().at(1).videoId, QStringLiteral("v2"));

        model.prependTrack(t3, 2); // caps at 2
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v3"));
        QCOMPARE(model.tracks().at(1).videoId, QStringLiteral("v1"));
    }

    void searchHistoryAddAndRemove()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        CacheDatabase db(tmp.path() + QStringLiteral("/hist.db"));
        QVERIFY(db.initialize());

        db.addSearchQuery(QStringLiteral("kanye west"));
        db.addSearchQuery(QStringLiteral("coldplay"));
        QCOMPARE(db.recentSearchQueries().size(), 2);

        db.removeSearchQuery(QStringLiteral("kanye west"));
        const QStringList remaining = db.recentSearchQueries();
        QCOMPARE(remaining.size(), 1);
        QCOMPARE(remaining.first(), QStringLiteral("coldplay"));
    }
};

QTEST_MAIN(TestDiscoveryAndPins)
#include "test_discovery_and_pins.moc"
