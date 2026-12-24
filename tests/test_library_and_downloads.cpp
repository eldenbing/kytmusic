#include "cache/CacheDatabase.h"
#include "models/TrackListModel.h"
#include "ytm/DiscoveryHelper.h"

#include <QTemporaryDir>
#include <QtTest>

using namespace KytMusic;

class TestLibraryAndDownloads : public QObject
{
    Q_OBJECT

private slots:
    void savedAlbumsCrudAndOrdering()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        CacheDatabase db(tmp.path() + QStringLiteral("/lib.db"));
        QVERIFY(db.initialize());

        QVERIFY(!db.isAlbumSaved(QStringLiteral("MPREb_1")));
        QVERIFY(db.savedAlbums().isEmpty());

        SavedAlbum a1;
        a1.browseId = QStringLiteral("MPREb_1");
        a1.playlistId = QStringLiteral("OLAK5uy_1");
        a1.title = QStringLiteral("Graduation");
        a1.artist = QStringLiteral("Kanye West");
        a1.artistBrowseId = QStringLiteral("UC_ye");
        a1.subtitle = QStringLiteral("Album • Kanye West • 2007");
        a1.year = QStringLiteral("2007");
        a1.isExplicit = true;
        a1.savedAt = 100;
        QVERIFY(db.saveAlbum(a1));

        SavedAlbum a2;
        a2.browseId = QStringLiteral("MPREb_2");
        a2.playlistId = QStringLiteral("OLAK5uy_2");
        a2.title = QStringLiteral("Parachutes");
        a2.artist = QStringLiteral("Coldplay");
        a2.year = QStringLiteral("2000");
        a2.savedAt = 200;
        QVERIFY(db.saveAlbum(a2));

        QVERIFY(db.isAlbumSaved(QStringLiteral("MPREb_1")));
        QVERIFY(db.isAlbumSaved(QStringLiteral("MPREb_2")));

        const QList<SavedAlbum> all = db.savedAlbums();
        QCOMPARE(all.size(), 2);
        QCOMPARE(all.at(0).browseId, QStringLiteral("MPREb_2"));
        QCOMPARE(all.at(1).browseId, QStringLiteral("MPREb_1"));
        QCOMPARE(all.at(1).year, QStringLiteral("2007"));
        QVERIFY(all.at(1).isExplicit);

        QVERIFY(db.removeSavedAlbum(QStringLiteral("MPREb_1")));
        QVERIFY(!db.isAlbumSaved(QStringLiteral("MPREb_1")));
        QCOMPARE(db.savedAlbums().size(), 1);
    }

    void downloadedTracksCrud()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        CacheDatabase db(tmp.path() + QStringLiteral("/dl.db"));
        QVERIFY(db.initialize());

        TrackItem t1;
        t1.videoId = QStringLiteral("vid_dl_1");
        t1.title = QStringLiteral("Yellow");
        t1.artists = {ArtistRef{QStringLiteral("Coldplay"), QStringLiteral("UC_cp")}};
        t1.durationSeconds = 266;

        DownloadedTrack rec;
        rec.videoId = t1.videoId;
        rec.track = t1;
        rec.filePath = tmp.path() + QStringLiteral("/vid_dl_1.opus");
        rec.fileSizeBytes = 4200000;
        rec.status = QStringLiteral("completed");
        rec.downloadedAt = 500;
        QVERIFY(db.upsertDownload(rec));

        const auto loaded = db.downloadedTrack(QStringLiteral("vid_dl_1"));
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->status, QStringLiteral("completed"));
        QCOMPARE(loaded->fileSizeBytes, 4200000);
        QCOMPARE(loaded->track.title, QStringLiteral("Yellow"));
        QCOMPARE(db.allDownloads().size(), 1);

        QVERIFY(db.removeDownload(QStringLiteral("vid_dl_1")));
        QVERIFY(!db.downloadedTrack(QStringLiteral("vid_dl_1")).has_value());

        QVERIFY(db.upsertDownload(rec));
        db.clearDownloads();
        QVERIFY(db.allDownloads().isEmpty());
    }

    void playlistDuplicateDetection()
    {
        TrackItem existing1;
        existing1.videoId = QStringLiteral("v_orig");
        existing1.title = QStringLiteral("Runaway");
        existing1.artists = {ArtistRef{QStringLiteral("Kanye West"), QStringLiteral("UC_ye")}};

        TrackItem exactIdMatch;
        exactIdMatch.videoId = QStringLiteral("v_orig");
        exactIdMatch.title = QStringLiteral("Different Label");

        TrackItem altIdSameSong;
        altIdSameSong.videoId = QStringLiteral("v_mv");
        altIdSameSong.title = QStringLiteral("Runaway (Official Audio)");
        altIdSameSong.artists = {ArtistRef{QStringLiteral("Kanye West - Topic"), QStringLiteral("UC_topic")}};

        TrackItem distinctTrack;
        distinctTrack.videoId = QStringLiteral("v_other");
        distinctTrack.title = QStringLiteral("All Of The Lights");
        distinctTrack.artists = {ArtistRef{QStringLiteral("Kanye West"), QStringLiteral("UC_ye")}};

        const QList<TrackItem> pl{existing1};
        QVERIFY(DiscoveryHelper::playlistContainsTrack(pl, exactIdMatch));
        QVERIFY(DiscoveryHelper::playlistContainsTrack(pl, altIdSameSong));
        QVERIFY(!DiscoveryHelper::playlistContainsTrack(pl, distinctTrack));
    }

    void trackListModelFilterSortAndMove()
    {
        TrackListModel model;
        TrackItem a;
        a.videoId = QStringLiteral("v1");
        a.title = QStringLiteral("Zebra");
        a.artists = {ArtistRef{QStringLiteral("Beta"), QString()}};
        a.durationSeconds = 300;

        TrackItem b;
        b.videoId = QStringLiteral("v2");
        b.title = QStringLiteral("Alpha");
        b.artists = {ArtistRef{QStringLiteral("Gamma"), QString()}};
        b.durationSeconds = 120;

        TrackItem c;
        c.videoId = QStringLiteral("v3");
        c.title = QStringLiteral("Middle");
        c.artists = {ArtistRef{QStringLiteral("AlphaArtist"), QString()}};
        c.durationSeconds = 200;

        model.setTracks({a, b, c});
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.totalCount(), 3);

        // Filter
        model.setFilterText(QStringLiteral("alp"));
        QCOMPARE(model.rowCount(), 2); // Alpha + AlphaArtist
        QCOMPARE(model.totalCount(), 3);
        QVERIFY(model.isFilteredOrSorted());
        QVERIFY(!model.moveTrack(0, 1)); // disabled while filtered

        model.resetFilterAndSort();
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v1"));

        // Sort Title A-Z
        model.setSortMode(TrackListModel::TitleAsc);
        QCOMPARE(model.tracks().at(0).title, QStringLiteral("Alpha"));
        QCOMPARE(model.tracks().at(1).title, QStringLiteral("Middle"));
        QCOMPARE(model.tracks().at(2).title, QStringLiteral("Zebra"));

        // Sort Artist A-Z
        model.setSortMode(TrackListModel::ArtistAsc);
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v3"));

        // Sort Duration
        model.setSortMode(TrackListModel::DurationAsc);
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v2"));

        // Sort Reverse
        model.setSortMode(TrackListModel::ReverseOrder);
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v3"));
        QCOMPARE(model.tracks().at(2).videoId, QStringLiteral("v1"));

        // Reset restores default order cleanly and allows moveTrack
        model.resetFilterAndSort();
        QVERIFY(model.moveTrack(0, 2));
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v2"));
        QCOMPARE(model.tracks().at(1).videoId, QStringLiteral("v3"));
        QCOMPARE(model.tracks().at(2).videoId, QStringLiteral("v1"));

        // applyShuffledOrder visibly reorders tracks to match shuffled queue order
        model.applyShuffledOrder({c, a, b});
        QCOMPARE(model.sortMode(), static_cast<int>(TrackListModel::Shuffled));
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v3"));
        QCOMPARE(model.tracks().at(1).videoId, QStringLiteral("v1"));
        QCOMPARE(model.tracks().at(2).videoId, QStringLiteral("v2"));
        model.setSortMode(TrackListModel::DefaultOrder);
        QCOMPARE(model.tracks().at(0).videoId, QStringLiteral("v2"));
    }
};

QTEST_MAIN(TestLibraryAndDownloads)
#include "test_library_and_downloads.moc"
