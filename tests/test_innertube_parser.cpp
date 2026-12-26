#include "cache/ArtworkCache.h"
#include "models/TrackListModel.h"
#include "player/PlaybackController.h"
#include "ytm/InnertubeClient.h"
#include "ytm/InnertubeParser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace KytMusic;

namespace {

QByteArray sampleHomeJson()
{
    return QByteArray(
        "{\"contents\":{\"singleColumnBrowseResultsRenderer\":{\"tabs\":[{\"tabRenderer\":{\"selected\":true,"
        "\"content\":{\"sectionListRenderer\":{\"header\":{\"chipCloudRenderer\":{\"chips\":[{\"chipCloudChipRenderer\":{"
        "\"text\":{\"runs\":[{\"text\":\"Relax\"}]},\"isSelected\":false,"
        "\"navigationEndpoint\":{\"browseEndpoint\":{\"params\":\"chip_relax\"}}}}]}},"
        "\"continuations\":[{\"nextContinuationData\":{\"continuation\":\"cont_home_2\"}}],"
        "\"contents\":[{\"musicCarouselShelfRenderer\":{\"header\":{\"musicCarouselShelfBasicHeaderRenderer\":{"
        "\"title\":{\"runs\":[{\"text\":\"Quick picks\"}]},\"moreContentButton\":{\"buttonRenderer\":{"
        "\"navigationEndpoint\":{\"browseEndpoint\":{\"browseId\":\"FEmusic_quick_picks\"}}}}}},"
        "\"contents\":[{\"musicTwoRowItemRenderer\":{\"title\":{\"runs\":[{\"text\":\"Midnight City\"}]},"
        "\"subtitle\":{\"runs\":[{\"text\":\"M83\",\"navigationEndpoint\":{\"browseEndpoint\":{\"browseId\":\"UCm83\","
        "\"browseEndpointContextSupportedConfigs\":{\"browseEndpointContextMusicConfig\":{\"pageType\":\"MUSIC_PAGE_TYPE_ARTIST\"}}}}},"
        "{\"text\":\" • \"},{\"text\":\"Hurry Up\",\"navigationEndpoint\":{\"browseEndpoint\":{\"browseId\":\"MPREb_album1\","
        "\"browseEndpointContextSupportedConfigs\":{\"browseEndpointContextMusicConfig\":{\"pageType\":\"MUSIC_PAGE_TYPE_ALBUM\"}}}}}]},"
        "\"thumbnailRenderer\":{\"musicThumbnailRenderer\":{\"thumbnail\":{\"thumbnails\":[{\"url\":\"https://img.example/1.jpg\"}]}}},"
        "\"navigationEndpoint\":{\"watchEndpoint\":{\"videoId\":\"vid123\",\"playlistId\":\"RDAMVMvid123\"}}}}]}}]}}}}]}}}");
}

QByteArray sampleSearchJson()
{
    return QByteArray(
        "{\"contents\":{\"tabbedSearchResultsRenderer\":{\"tabs\":[{\"tabRenderer\":{\"selected\":true,"
        "\"content\":{\"sectionListRenderer\":{\"header\":{\"chipCloudRenderer\":{\"chips\":[{\"chipCloudChipRenderer\":{"
        "\"text\":{\"runs\":[{\"text\":\"Songs\"}]},\"isSelected\":false,"
        "\"navigationEndpoint\":{\"searchEndpoint\":{\"params\":\"filter_songs\"}}}}]}},"
        "\"contents\":[{\"musicCardShelfRenderer\":{\"title\":{\"runs\":[{\"text\":\"Daft Punk\"}]},"
        "\"subtitle\":{\"runs\":[{\"text\":\"Artist\"}]},\"onTap\":{\"browseEndpoint\":{\"browseId\":\"UCdaft\"}}}},"
        "{\"musicShelfRenderer\":{\"title\":{\"runs\":[{\"text\":\"Songs\"}]},\"contents\":[{\"musicResponsiveListItemRenderer\":{"
        "\"playlistItemData\":{\"videoId\":\"song_abc\"},\"flexColumns\":[{\"musicResponsiveListItemFlexColumnRenderer\":{"
        "\"text\":{\"runs\":[{\"text\":\"Instant Crush\"}]}}},{\"musicResponsiveListItemFlexColumnRenderer\":{"
        "\"text\":{\"runs\":[{\"text\":\"Daft Punk\",\"navigationEndpoint\":{\"browseEndpoint\":{\"browseId\":\"UCdaft\"}}},"
        "{\"text\":\" • \"},{\"text\":\"5:37\"}]}}}]}}]}}]}}}}]}}}");
}

QByteArray sampleAlbumJson()
{
    return QByteArray(
        "{\"header\":{\"musicResponsiveHeaderRenderer\":{\"title\":{\"runs\":[{\"text\":\"Random Access Memories\"}]},"
        "\"subtitle\":{\"runs\":[{\"text\":\"Album • 2013\"}]},\"buttons\":[{\"musicPlayButtonRenderer\":{"
        "\"playNavigationEndpoint\":{\"watchPlaylistEndpoint\":{\"playlistId\":\"OLAK5uy_ram\"}}}}]}},"
        "\"contents\":{\"twoColumnBrowseResultsRenderer\":{\"secondaryContents\":{\"sectionListRenderer\":{\"contents\":[{"
        "\"musicShelfRenderer\":{\"contents\":[{\"musicResponsiveListItemRenderer\":{\"playlistItemData\":{\"videoId\":\"ram_01\"},"
        "\"flexColumns\":[{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":[{\"text\":\"Give Life Back to Music\"}]}}}],"
        "\"fixedColumns\":[{\"musicResponsiveListItemFixedColumnRenderer\":{\"text\":{\"runs\":[{\"text\":\"4:35\"}]}}}]}}]}}]}}}}}");
}

QByteArray sampleNextJson()
{
    return QByteArray(
        "{\"contents\":{\"singleColumnMusicWatchNextResultsRenderer\":{\"tabbedRenderer\":{\"watchNextTabbedResultsRenderer\":{\"tabs\":["
        "{\"tabRenderer\":{\"title\":\"Up next\",\"content\":{\"musicQueueRenderer\":{\"content\":{\"playlistPanelRenderer\":{"
        "\"playlistId\":\"RDAMVMram_01\",\"contents\":[{\"playlistPanelVideoRenderer\":{\"videoId\":\"ram_01\","
        "\"title\":{\"runs\":[{\"text\":\"Give Life Back to Music\"}]},\"lengthText\":{\"runs\":[{\"text\":\"4:35\"}]}}}]}}}}}},"
        "{\"tabRenderer\":{\"title\":\"Lyrics\",\"endpoint\":{\"browseEndpoint\":{\"browseId\":\"MPLYt_123\"}}}},"
        "{\"tabRenderer\":{\"title\":\"Related\",\"endpoint\":{\"browseEndpoint\":{\"browseId\":\"MPTRt_456\"}}}}]}}}}}");
}

} // namespace

class TestInnertubeParser : public QObject
{
    Q_OBJECT

private slots:
    void testParseHome()
    {
        const QJsonObject root = QJsonDocument::fromJson(sampleHomeJson()).object();
        const HomePageData page = InnertubeParser::parseHome(root);

        QCOMPARE(page.chips.size(), 1);
        QCOMPARE(page.chips.first().title, QStringLiteral("Relax"));
        QCOMPARE(page.chips.first().params, QStringLiteral("chip_relax"));
        QCOMPARE(page.continuation, QStringLiteral("cont_home_2"));
        QCOMPARE(page.shelves.size(), 1);
        QCOMPARE(page.shelves.first().title, QStringLiteral("Quick picks"));
        QCOMPARE(page.shelves.first().browseId, QStringLiteral("FEmusic_quick_picks"));
        QCOMPARE(page.shelves.first().items.size(), 1);
        QCOMPARE(page.shelves.first().items.first().videoId, QStringLiteral("vid123"));
        QCOMPARE(page.shelves.first().items.first().album.browseId, QStringLiteral("MPREb_album1"));
    }

    void testParseSearch()
    {
        const SearchResultsData res = InnertubeParser::parseSearch(QJsonDocument::fromJson(sampleSearchJson()).object());
        QCOMPARE(res.filters.size(), 1);
        QCOMPARE(res.filters.first().label, QStringLiteral("Songs"));
        QVERIFY(res.hasTopResult);
        QCOMPARE(res.topResult.browseId, QStringLiteral("UCdaft"));
        QCOMPARE(res.topResult.kind, ShelfItem::Kind::Artist);
        QCOMPARE(res.tracks.size(), 1);
        QCOMPARE(res.tracks.first().videoId, QStringLiteral("song_abc"));
        QCOMPARE(res.tracks.first().durationSeconds, 337);
    }

    void testParseBrowseAlbumAndNextAndLyrics()
    {
        const BrowseDetailData detail = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(sampleAlbumJson()).object(), QStringLiteral("MPREb_ram"));
        QVERIFY(detail.isAlbum);
        QCOMPARE(detail.playlistId, QStringLiteral("OLAK5uy_ram"));
        QCOMPARE(detail.tracks.size(), 1);
        QCOMPARE(detail.tracks.first().album.title, QStringLiteral("Random Access Memories"));
        QCOMPARE(detail.tracks.first().durationSeconds, 275);

        const NextQueueData nextData = InnertubeParser::parseNext(QJsonDocument::fromJson(sampleNextJson()).object());
        QCOMPARE(nextData.playlistId, QStringLiteral("RDAMVMram_01"));
        QCOMPARE(nextData.lyricsBrowseId, QStringLiteral("MPLYt_123"));
        QCOMPARE(nextData.relatedBrowseId, QStringLiteral("MPTRt_456"));
        QCOMPARE(nextData.tracks.size(), 1);
        QCOMPARE(nextData.tracks.first().videoId, QStringLiteral("ram_01"));
    }

    void testResponseLoggedInState()
    {
        const QByteArray loggedInJson(
            "{\"responseContext\":{\"serviceTrackingParams\":[{\"service\":\"GFEEDBACK\","
            "\"params\":[{\"key\":\"logged_in\",\"value\":\"1\"}]}]}}");
        QCOMPARE(InnertubeClient::responseLoggedInState(QJsonDocument::fromJson(loggedInJson).object()), 1);

        const QByteArray loggedOutJson(
            "{\"responseContext\":{\"serviceTrackingParams\":[{\"service\":\"GFEEDBACK\","
            "\"params\":[{\"key\":\"logged_in\",\"value\":\"0\"}]}]}}");
        QCOMPARE(InnertubeClient::responseLoggedInState(QJsonDocument::fromJson(loggedOutJson).object()), 0);

        const QByteArray unknownJson("{\"responseContext\":{}}");
        QCOMPARE(InnertubeClient::responseLoggedInState(QJsonDocument::fromJson(unknownJson).object()), -1);
    }

    void testTrackListModelPopulatesImageSource()
    {
        TrackItem t;
        t.videoId = QStringLiteral("vid_img_1");
        t.title = QStringLiteral("Song With Art");
        t.thumbnailUrl = QStringLiteral("https://lh3.googleusercontent.com/art=w120-h120");

        TrackListModel model;
        model.setTracks({t});

        const QModelIndex idx = model.index(0, 0);
        const QString directSource = model.data(idx, TrackListModel::ImageSourceRole).toString();
        const QVariantMap roleMap = model.data(idx, TrackListModel::TrackMapRole).toMap();
        const QVariantMap getterMap = model.trackMapAt(0);

        QVERIFY(directSource.startsWith(QStringLiteral("image://artwork/")));
        QCOMPARE(roleMap.value(QStringLiteral("imageSource")).toString(), directSource);
        QCOMPARE(getterMap.value(QStringLiteral("imageSource")).toString(), directSource);
    }

    void testParseSearchAlbumsExtractsRunBrowseIdAndTopResultTitleEndpoint()
    {
        const QByteArray albumSearchJson = R"({
          "contents": {
            "tabbedSearchResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "selected": true,
                  "content": {
                    "sectionListRenderer": {
                      "contents": [
                        {
                          "musicCardShelfRenderer": {
                            "title": {
                              "runs": [{
                                "text": "Beautiful Dark",
                                "navigationEndpoint": {
                                  "browseEndpoint": {
                                    "browseId": "MPREb_top_album",
                                    "browseEndpointContextSupportedConfigs": {
                                      "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ALBUM" }
                                    }
                                  }
                                }
                              }]
                            },
                            "subtitle": { "runs": [{ "text": "Album • Artist" }] }
                          }
                        },
                        {
                          "musicShelfRenderer": {
                            "title": { "runs": [{ "text": "Albums" }] },
                            "contents": [{
                              "musicResponsiveListItemRenderer": {
                                "flexColumns": [{
                                  "musicResponsiveListItemFlexColumnRenderer": {
                                    "text": {
                                      "runs": [{
                                        "text": "Dark Album",
                                        "navigationEndpoint": {
                                          "browseEndpoint": {
                                            "browseId": "MPREb_run_album",
                                            "params": "alb_p",
                                            "browseEndpointContextSupportedConfigs": {
                                              "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ALBUM" }
                                            }
                                          }
                                        }
                                      }]
                                    }
                                  }
                                }]
                              }
                            }]
                          }
                        }
                      ]
                    }
                  }
                }
              }]
            }
          }
        })";

        const SearchResultsData res = InnertubeParser::parseSearch(QJsonDocument::fromJson(albumSearchJson).object());
        QVERIFY(res.hasTopResult);
        QCOMPARE(res.topResult.browseId, QStringLiteral("MPREb_top_album"));
        QCOMPARE(res.topResult.kind, ShelfItem::Kind::Album);
        QCOMPARE(res.shelves.size(), 1);
        QCOMPARE(res.shelves.first().items.size(), 1);
        QCOMPARE(res.shelves.first().items.first().browseId, QStringLiteral("MPREb_run_album"));
        QCOMPARE(res.shelves.first().items.first().kind, ShelfItem::Kind::Album);
    }

    void testParseBrowseAlbumExtractsStraplineArtistFallback()
    {
        const QByteArray twoColAlbumJson = R"({
          "contents": {
            "twoColumnBrowseResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "content": {
                    "sectionListRenderer": {
                      "contents": [{
                        "musicResponsiveHeaderRenderer": {
                          "title": { "runs": [{ "text": "Graduation" }] },
                          "straplineTextOne": {
                            "runs": [{
                              "text": "Kanye West",
                              "navigationEndpoint": {
                                "browseEndpoint": {
                                  "browseId": "UC_kanye",
                                  "browseEndpointContextSupportedConfigs": {
                                    "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ARTIST" }
                                  }
                                }
                              }
                            }]
                          },
                          "subtitle": { "runs": [{ "text": "Album" }, { "text": " • " }, { "text": "2007" }] }
                        }
                      }]
                    }
                  }
                }
              }],
              "secondaryContents": {
                "sectionListRenderer": {
                  "contents": [{
                    "musicShelfRenderer": {
                      "contents": [{
                        "musicResponsiveListItemRenderer": {
                          "playlistItemData": { "videoId": "iwonder_1" },
                          "flexColumns": [{
                            "musicResponsiveListItemFlexColumnRenderer": {
                              "text": { "runs": [{ "text": "I Wonder" }] }
                            }
                          }],
                          "fixedColumns": [{
                            "musicResponsiveListItemFixedColumnRenderer": {
                              "text": { "runs": [{ "text": "4:03" }] }
                            }
                          }]
                        }
                      }]
                    }
                  }]
                }
              }
            }
          }
        })";

        const BrowseDetailData detail = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(twoColAlbumJson).object(), QStringLiteral("MPREb_grad"));
        QVERIFY(detail.isAlbum);
        QCOMPARE(detail.tracks.size(), 1);
        QCOMPARE(detail.tracks.first().title, QStringLiteral("I Wonder"));
        QCOMPARE(detail.tracks.first().album.title, QStringLiteral("Graduation"));
        QCOMPARE(detail.tracks.first().artists.size(), 1);
        QCOMPARE(detail.tracks.first().artists.first().name, QStringLiteral("Kanye West"));
        QCOMPARE(detail.tracks.first().artists.first().browseId, QStringLiteral("UC_kanye"));
    }

    void testDeduplicateCleanAndExplicitTracksAndShelves()
    {
        const QByteArray searchTracksJson = R"json({
          "contents": {
            "tabbedSearchResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "selected": true,
                  "content": {
                    "sectionListRenderer": {
                      "contents": [
                        {
                          "musicShelfRenderer": {
                            "title": { "runs": [{ "text": "Songs" }] },
                            "contents": [
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "stronger_clean_1" },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Stronger" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                      { "text": " • " }, { "text": "5:11" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "stronger_explicit" },
                                  "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Stronger" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                      { "text": " • " }, { "text": "5:11" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "stronger_clean_tagged" },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Stronger (Clean)" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                      { "text": " • " }, { "text": "5:11" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "homecoming_normal" },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Homecoming" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                      { "text": " • " }, { "text": "3:23" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "stronger_live" },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Stronger (Live)" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                      { "text": " • " }, { "text": "5:30" }
                                    ] } } }
                                  ]
                                }
                              }
                            ]
                          }
                        },
                        {
                          "musicShelfRenderer": {
                            "title": { "runs": [{ "text": "Albums" }] },
                            "contents": [
                              {
                                "musicResponsiveListItemRenderer": {
                                  "navigationEndpoint": {
                                    "browseEndpoint": {
                                      "browseId": "MPREb_grad_clean",
                                      "browseEndpointContextSupportedConfigs": {
                                        "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ALBUM" }
                                      }
                                    }
                                  },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Graduation" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Album" }, { "text": " • " }, { "text": "Kanye West" }, { "text": " • " }, { "text": "2007" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                  "navigationEndpoint": {
                                    "browseEndpoint": {
                                      "browseId": "MPREb_grad_explicit",
                                      "browseEndpointContextSupportedConfigs": {
                                        "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ALBUM" }
                                      }
                                    }
                                  },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Graduation" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Album" }, { "text": " • " }, { "text": "Kanye West" }, { "text": " • " }, { "text": "2007" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "navigationEndpoint": {
                                    "browseEndpoint": {
                                      "browseId": "MPREb_grad_clean_tag",
                                      "browseEndpointContextSupportedConfigs": {
                                        "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ALBUM" }
                                      }
                                    }
                                  },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Graduation [Clean]" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Album" }, { "text": " • " }, { "text": "Kanye West" }, { "text": " • " }, { "text": "2007" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "navigationEndpoint": {
                                    "browseEndpoint": {
                                      "browseId": "MPREb_808s",
                                      "browseEndpointContextSupportedConfigs": {
                                        "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ALBUM" }
                                      }
                                    }
                                  },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "808s & Heartbreak" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Album" }, { "text": " • " }, { "text": "Kanye West" }, { "text": " • " }, { "text": "2008" }
                                    ] } } }
                                  ]
                                }
                              }
                            ]
                          }
                        }
                      ]
                    }
                  }
                }
              }]
            }
          }
        })json";

        const SearchResultsData res = InnertubeParser::parseSearch(QJsonDocument::fromJson(searchTracksJson).object());
        QCOMPARE(res.tracks.size(), 3);
        QCOMPARE(res.tracks.at(0).videoId, QStringLiteral("stronger_explicit"));
        QVERIFY(res.tracks.at(0).isExplicit);
        QCOMPARE(res.tracks.at(1).videoId, QStringLiteral("homecoming_normal"));
        QVERIFY(!res.tracks.at(1).isExplicit);
        QCOMPARE(res.tracks.at(2).videoId, QStringLiteral("stronger_live"));

        QCOMPARE(res.shelves.size(), 1);
        const auto &albums = res.shelves.first().items;
        QCOMPARE(albums.size(), 2);
        QCOMPARE(albums.at(0).browseId, QStringLiteral("MPREb_grad_explicit"));
        QVERIFY(albums.at(0).isExplicit);
        QCOMPARE(albums.at(1).browseId, QStringLiteral("MPREb_808s"));
        QVERIFY(!albums.at(1).isExplicit);
    }

    void testSearchTopResultPrefersExplicitCounterpart()
    {
        const QByteArray searchJson = R"({
          "contents": {
            "tabbedSearchResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "selected": true,
                  "content": {
                    "sectionListRenderer": {
                      "contents": [
                        {
                          "musicCardShelfRenderer": {
                            "title": { "runs": [{ "text": "POWER" }] },
                            "subtitle": { "runs": [
                              { "text": "Song" }, { "text": " • " },
                              { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } }
                            ] },
                            "onTap": { "watchEndpoint": { "videoId": "power_clean_vid" } }
                          }
                        },
                        {
                          "musicShelfRenderer": {
                            "title": { "runs": [{ "text": "Songs" }] },
                            "contents": [{
                              "musicResponsiveListItemRenderer": {
                                "playlistItemData": { "videoId": "power_explicit_vid" },
                                "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                "flexColumns": [
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "POWER" }] } } },
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                    { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                    { "text": " • " }, { "text": "4:52" }
                                  ] } } }
                                ]
                              }
                            }]
                          }
                        }
                      ]
                    }
                  }
                }
              }]
            }
          }
        })";

        const SearchResultsData res = InnertubeParser::parseSearch(QJsonDocument::fromJson(searchJson).object());
        QVERIFY(res.hasTopResult);
        QVERIFY(res.topResult.isExplicit);
        QCOMPARE(res.topResult.videoId, QStringLiteral("power_explicit_vid"));
    }

    void testBrowseDetailExplicitDetectionAndOtherVersions()
    {
        const QByteArray cleanAlbumJson = R"json({
          "header": {
            "musicResponsiveHeaderRenderer": {
              "title": { "runs": [{ "text": "My Beautiful Dark Twisted Fantasy (Clean)" }] },
              "subtitle": { "runs": [{ "text": "Album • 2010" }] },
              "straplineTextOne": { "runs": [{ "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } }] }
            }
          },
          "contents": {
            "twoColumnBrowseResultsRenderer": {
              "secondaryContents": {
                "sectionListRenderer": {
                  "contents": [
                    {
                      "musicShelfRenderer": {
                        "contents": [{
                          "musicResponsiveListItemRenderer": {
                            "playlistItemData": { "videoId": "dark_fantasy_clean" },
                            "flexColumns": [{
                              "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Dark Fantasy" }] } }
                            }],
                            "fixedColumns": [{
                              "musicResponsiveListItemFixedColumnRenderer": { "text": { "runs": [{ "text": "4:40" }] } }
                            }]
                          }
                        }]
                      }
                    },
                    {
                      "musicCarouselShelfRenderer": {
                        "header": {
                          "musicCarouselShelfBasicHeaderRenderer": {
                            "title": { "runs": [{ "text": "Other versions" }] }
                          }
                        },
                        "contents": [{
                          "musicTwoRowItemRenderer": {
                            "title": { "runs": [{ "text": "My Beautiful Dark Twisted Fantasy" }] },
                            "subtitle": { "runs": [{ "text": "Album • 2010" }] },
                            "subtitleBadges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                            "navigationEndpoint": {
                              "browseEndpoint": {
                                "browseId": "MPREb_mbdtf_explicit",
                                "browseEndpointContextSupportedConfigs": {
                                  "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ALBUM" }
                                }
                              }
                            }
                          }
                        }]
                      }
                    }
                  ]
                }
              }
            }
          }
        })json";

        const BrowseDetailData detail = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(cleanAlbumJson).object(), QStringLiteral("MPREb_mbdtf_clean"));
        QVERIFY(detail.isAlbum);
        QVERIFY(!detail.isExplicit);
        QCOMPARE(detail.shelves.size(), 1);
        QCOMPARE(detail.shelves.first().title, QStringLiteral("Other versions"));
        QCOMPARE(detail.shelves.first().items.size(), 1);
        const ShelfItem &otherVer = detail.shelves.first().items.first();
        QVERIFY(otherVer.isExplicit);
        QCOMPARE(otherVer.browseId, QStringLiteral("MPREb_mbdtf_explicit"));
        QCOMPARE(InnertubeParser::normalizeEditionTitle(detail.title),
                 InnertubeParser::normalizeEditionTitle(otherVer.title));

        const QByteArray explicitAlbumJson = R"({
          "header": {
            "musicResponsiveHeaderRenderer": {
              "title": { "runs": [{ "text": "Yeezus" }] },
              "subtitle": { "runs": [{ "text": "Album • 2013" }] },
              "subtitleBadges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }]
            }
          },
          "contents": {
            "twoColumnBrowseResultsRenderer": {
              "secondaryContents": { "sectionListRenderer": { "contents": [] } }
            }
          }
        })";
        const BrowseDetailData explicitDetail = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(explicitAlbumJson).object(), QStringLiteral("MPREb_yeezus"));
        QVERIFY(explicitDetail.isExplicit);
    }

    void testArtworkUrlUpgrade()
    {
        QCOMPARE(ArtworkCache::upgradeArtworkUrl(
                     QStringLiteral("https://lh3.googleusercontent.com/abc123=w120-h120-l90-rj"), 1200),
                 QStringLiteral("https://lh3.googleusercontent.com/abc123=w1200-h1200-l90-rj"));

        QCOMPARE(ArtworkCache::upgradeArtworkUrl(
                     QStringLiteral("https://yt3.ggpht.com/xyz=s120-c-k-c0x00ffffff-no-rj"), 1200),
                 QStringLiteral("https://yt3.ggpht.com/xyz=s1200-c-k-c0x00ffffff-no-rj"));

        QCOMPARE(ArtworkCache::upgradeArtworkUrl(
                     QStringLiteral("https://lh3.googleusercontent.com/wide=w240-h120-l90-rj"), 1200),
                 QStringLiteral("https://lh3.googleusercontent.com/wide=w1200-h600-l90-rj"));

        QCOMPARE(ArtworkCache::upgradeArtworkUrl(
                     QStringLiteral("https://lh3.googleusercontent.com/big=w1400-h1400-l90-rj"), 1200),
                 QStringLiteral("https://lh3.googleusercontent.com/big=w1400-h1400-l90-rj"));

        QCOMPARE(ArtworkCache::upgradeArtworkUrl(
                     QStringLiteral("https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg"), 1200),
                 QStringLiteral("https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg"));

        QCOMPARE(ArtworkCache::upgradeArtworkUrl(
                     QStringLiteral("https://lh3.googleusercontent.com/bare_id_no_suffix"), 1200),
                 QStringLiteral("https://lh3.googleusercontent.com/bare_id_no_suffix=w1200-h1200-l90-rj"));
    }

    void testExplicitAudioFourTierPriorityAndNextDeduplication()
    {
        QCOMPARE(InnertubeParser::explicitAudioScore(true, false), 4);
        QCOMPARE(InnertubeParser::explicitAudioScore(true, true), 3);
        QCOMPARE(InnertubeParser::explicitAudioScore(false, false), 2);
        QCOMPARE(InnertubeParser::explicitAudioScore(false, true), 1);

        // Next/Radio queue containing clean music video, explicit music video, clean audio, and explicit official audio
        const QByteArray nextJson = R"json({
          "contents": {
            "singleColumnMusicWatchNextResultsRenderer": {
              "tabbedRenderer": {
                "watchNextTabbedResultsRenderer": {
                  "tabs": [{
                    "tabRenderer": {
                      "title": "Up next",
                      "content": {
                        "musicQueueRenderer": {
                          "content": {
                            "playlistPanelRenderer": {
                              "playlistId": "RDAMVMtest",
                              "contents": [
                                {
                                  "playlistPanelVideoRenderer": {
                                    "videoId": "all_falls_mv_clean",
                                    "title": { "runs": [{ "text": "All Falls Down" }] },
                                    "lengthText": { "runs": [{ "text": "3:50" }] },
                                    "navigationEndpoint": {
                                      "watchEndpoint": {
                                        "videoId": "all_falls_mv_clean",
                                        "watchEndpointMusicSupportedConfigs": {
                                          "watchEndpointMusicConfig": { "musicVideoType": "MUSIC_VIDEO_TYPE_OMV" }
                                        }
                                      }
                                    },
                                    "longBylineText": { "runs": [{ "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } }] }
                                  }
                                },
                                {
                                  "playlistPanelVideoRenderer": {
                                    "videoId": "all_falls_mv_explicit",
                                    "title": { "runs": [{ "text": "All Falls Down" }] },
                                    "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                    "lengthText": { "runs": [{ "text": "3:44" }] },
                                    "navigationEndpoint": {
                                      "watchEndpoint": {
                                        "videoId": "all_falls_mv_explicit",
                                        "watchEndpointMusicSupportedConfigs": {
                                          "watchEndpointMusicConfig": { "musicVideoType": "MUSIC_VIDEO_TYPE_OMV" }
                                        }
                                      }
                                    },
                                    "longBylineText": { "runs": [{ "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } }] }
                                  }
                                },
                                {
                                  "playlistPanelVideoRenderer": {
                                    "videoId": "all_falls_song_explicit",
                                    "title": { "runs": [{ "text": "All Falls Down" }] },
                                    "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                    "lengthText": { "runs": [{ "text": "3:43" }] },
                                    "navigationEndpoint": {
                                      "watchEndpoint": {
                                        "videoId": "all_falls_song_explicit",
                                        "watchEndpointMusicSupportedConfigs": {
                                          "watchEndpointMusicConfig": { "musicVideoType": "MUSIC_VIDEO_TYPE_ATV" }
                                        }
                                      }
                                    },
                                    "longBylineText": { "runs": [{ "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } }] }
                                  }
                                },
                                {
                                  "playlistPanelVideoRenderer": {
                                    "videoId": "spaceship_mv",
                                    "title": { "runs": [{ "text": "Spaceship" }] },
                                    "lengthText": { "runs": [{ "text": "5:24" }] },
                                    "navigationEndpoint": {
                                      "watchEndpoint": {
                                        "videoId": "spaceship_mv",
                                        "watchEndpointMusicSupportedConfigs": {
                                          "watchEndpointMusicConfig": { "musicVideoType": "MUSIC_VIDEO_TYPE_UGC" }
                                        }
                                      }
                                    },
                                    "longBylineText": { "runs": [{ "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } }] }
                                  }
                                },
                                {
                                  "playlistPanelVideoRenderer": {
                                    "videoId": "spaceship_atv",
                                    "title": { "runs": [{ "text": "Spaceship" }] },
                                    "lengthText": { "runs": [{ "text": "5:24" }] },
                                    "navigationEndpoint": {
                                      "watchEndpoint": {
                                        "videoId": "spaceship_atv",
                                        "watchEndpointMusicSupportedConfigs": {
                                          "watchEndpointMusicConfig": { "musicVideoType": "MUSIC_VIDEO_TYPE_ATV" }
                                        }
                                      }
                                    },
                                    "longBylineText": { "runs": [{ "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } }] }
                                  }
                                }
                              ]
                            }
                          }
                        }
                      }
                    }
                  }]
                }
              }
            }
          }
        })json";

        const NextQueueData nextData = InnertubeParser::parseNext(QJsonDocument::fromJson(nextJson).object());
        QCOMPARE(nextData.tracks.size(), 2);
        // Explicit Official Audio (score 4) won over Explicit MV (3) and Clean MV (1)
        QCOMPARE(nextData.tracks.at(0).videoId, QStringLiteral("all_falls_song_explicit"));
        QVERIFY(nextData.tracks.at(0).isExplicit);
        QVERIFY(!nextData.tracks.at(0).isVideo);
        // Clean Official Audio (score 2) won over Clean UGC Video (1)
        QCOMPARE(nextData.tracks.at(1).videoId, QStringLiteral("spaceship_atv"));
        QVERIFY(!nextData.tracks.at(1).isVideo);
    }

    void testParseSearchAllTracksAndFindBestExplicitAudioMatch()
    {
        const QByteArray multiVersionSearch = R"json({
          "contents": {
            "tabbedSearchResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "selected": true,
                  "content": {
                    "sectionListRenderer": {
                      "contents": [
                        {
                          "musicCardShelfRenderer": {
                            "title": { "runs": [{ "text": "Stronger" }] },
                            "subtitle": { "runs": [
                              { "text": "Video" }, { "text": " • " },
                              { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } }
                            ] },
                            "onTap": {
                              "watchEndpoint": {
                                "videoId": "stronger_mv",
                                "watchEndpointMusicSupportedConfigs": {
                                  "watchEndpointMusicConfig": { "musicVideoType": "MUSIC_VIDEO_TYPE_OMV" }
                                }
                              }
                            }
                          }
                        },
                        {
                          "musicShelfRenderer": {
                            "title": { "runs": [{ "text": "Songs" }] },
                            "contents": [
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "stronger_clean_atv" },
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Stronger (Clean)" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                      { "text": " • " }, { "text": "5:12" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "stronger_exp_atv" },
                                  "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Stronger" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                      { "text": " • " }, { "text": "Graduation" },
                                      { "text": " • " }, { "text": "5:11" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "stronger_live_exp" },
                                  "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Stronger (Live)" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Kanye West", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_kanye" } } },
                                      { "text": " • " }, { "text": "5:10" }
                                    ] } } }
                                  ]
                                }
                              },
                              {
                                "musicResponsiveListItemRenderer": {
                                  "playlistItemData": { "videoId": "stronger_wrong_artist" },
                                  "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                  "flexColumns": [
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Stronger" }] } } },
                                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [
                                      { "text": "Cover Band", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_cover" } } },
                                      { "text": " • " }, { "text": "5:11" }
                                    ] } } }
                                  ]
                                }
                              }
                            ]
                          }
                        }
                      ]
                    }
                  }
                }
              }]
            }
          }
        })json";

        const QJsonObject root = QJsonDocument::fromJson(multiVersionSearch).object();
        const QList<TrackItem> allTracks = InnertubeParser::parseSearchAllTracks(root);
        // parseSearchAllTracks preserves all un-deduplicated Song & Video candidates
        QCOMPARE(allTracks.size(), 5);
        QCOMPARE(allTracks.at(0).videoId, QStringLiteral("stronger_mv"));
        QVERIFY(allTracks.at(0).isVideo);

        // Search topResult itself upgrades to Explicit Audio
        const SearchResultsData searchRes = InnertubeParser::parseSearch(root);
        QVERIFY(searchRes.hasTopResult);
        QCOMPARE(searchRes.topResult.videoId, QStringLiteral("stronger_exp_atv"));
        QVERIFY(searchRes.topResult.isExplicit);
        QVERIFY(!searchRes.topResult.isVideo);

        // Auto-resolve explicit audio matcher selects stronger_exp_atv from a clean video
        TrackItem originalVideo;
        originalVideo.videoId = QStringLiteral("stronger_mv");
        originalVideo.title = QStringLiteral("Stronger");
        originalVideo.artists = {ArtistRef{QStringLiteral("Kanye West"), QStringLiteral("UC_kanye")}};
        originalVideo.durationSeconds = 320;
        originalVideo.isVideo = true;
        originalVideo.isExplicit = false;

        const auto matched = PlaybackController::findBestExplicitAudioMatch(originalVideo, allTracks);
        QVERIFY(matched.has_value());
        QCOMPARE(matched->videoId, QStringLiteral("stronger_exp_atv"));
        QVERIFY(matched->isExplicit);
        QVERIFY(!matched->isVideo);
    }

    void testLikeStatusNoFalsePositivesAndContinuation()
    {
        auto makeMenuLikeItem = [](const QString &defaultStatus, bool isToggled) {
            return QJsonObject{
                {QStringLiteral("toggleMenuServiceItemRenderer"),
                 QJsonObject{
                     {QStringLiteral("isToggled"), isToggled},
                     {QStringLiteral("defaultIcon"), QJsonObject{{QStringLiteral("iconType"), QStringLiteral("LIKE")}}},
                     {QStringLiteral("defaultServiceEndpoint"),
                      QJsonObject{{QStringLiteral("likeEndpoint"), QJsonObject{{QStringLiteral("status"), defaultStatus}}}}},
                 }},
            };
        };

        auto makeCol = [](const QString &text) {
            const QJsonArray runs{QJsonObject{{QStringLiteral("text"), text}}};
            const QJsonObject textObj{{QStringLiteral("runs"), runs}};
            const QJsonObject colRenderer{{QStringLiteral("text"), textObj}};
            return QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"), colRenderer}};
        };

        auto makeRow = [&](const QString &vid, const QString &title, const QString &buttonStatus, const QJsonArray &menuItems) {
            const QJsonObject likeBtn{{QStringLiteral("likeStatus"), buttonStatus}};
            const QJsonObject menuRenderer{
                {QStringLiteral("topLevelButtons"),
                 QJsonArray{QJsonObject{{QStringLiteral("likeButtonRenderer"), likeBtn}}}},
                {QStringLiteral("items"), menuItems},
            };
            const QJsonObject renderer{
                {QStringLiteral("playlistItemData"), QJsonObject{{QStringLiteral("videoId"), vid}}},
                {QStringLiteral("flexColumns"), QJsonArray{makeCol(title), makeCol(QStringLiteral("Artist A"))}},
                {QStringLiteral("menu"), QJsonObject{{QStringLiteral("menuRenderer"), menuRenderer}}},
            };
            return QJsonObject{{QStringLiteral("musicResponsiveListItemRenderer"), renderer}};
        };

        // Case 1: Continuation shelf parses tracks + continuation token + accurate likeStatus
        const QJsonObject menuOnlyMenu{
            {QStringLiteral("menuRenderer"),
             QJsonObject{{QStringLiteral("items"), QJsonArray{makeMenuLikeItem(QStringLiteral("LIKE"), false)}}}},
        };
        const QJsonObject menuOnlyRenderer{
            {QStringLiteral("playlistItemData"), QJsonObject{{QStringLiteral("videoId"), QStringLiteral("vid_menu_unliked")}}},
            {QStringLiteral("flexColumns"), QJsonArray{makeCol(QStringLiteral("Menu Only Unliked"))}},
            {QStringLiteral("menu"), menuOnlyMenu},
        };
        const QJsonArray contItems{
            // Unliked track whose menu item has defaultServiceEndpoint status "LIKE" (Add to liked) & isToggled: false
            makeRow(QStringLiteral("vid_unliked"), QStringLiteral("Unliked Song"),
                    QStringLiteral("INDIFFERENT"),
                    QJsonArray{makeMenuLikeItem(QStringLiteral("LIKE"), false)}),
            // Liked track with buttonStatus LIKE
            makeRow(QStringLiteral("vid_liked"), QStringLiteral("Liked Song"),
                    QStringLiteral("LIKE"),
                    QJsonArray{makeMenuLikeItem(QStringLiteral("INDIFFERENT"), true)}),
            // Unliked track without topLevelButtons status relies on menu item
            QJsonObject{{QStringLiteral("musicResponsiveListItemRenderer"), menuOnlyRenderer}},
        };
        const QJsonObject contData{{QStringLiteral("continuation"), QStringLiteral("NEXT_CONT_TOKEN")}};
        const QJsonObject shelfCont{
            {QStringLiteral("contents"), contItems},
            {QStringLiteral("continuations"),
             QJsonArray{QJsonObject{{QStringLiteral("nextContinuationData"), contData}}}},
        };
        const QJsonObject contRoot{
            {QStringLiteral("continuationContents"),
             QJsonObject{{QStringLiteral("musicPlaylistShelfContinuation"), shelfCont}}},
        };

        const BrowseDetailData detail = InnertubeParser::parseBrowseDetail(contRoot, QStringLiteral("VLPL_TEST"));
        QCOMPARE(detail.tracks.size(), 3);
        QCOMPARE(detail.continuation, QStringLiteral("NEXT_CONT_TOKEN"));
        QCOMPARE(detail.tracks.at(0).likeStatus, QStringLiteral("INDIFFERENT"));
        QCOMPARE(detail.tracks.at(1).likeStatus, QStringLiteral("LIKE"));
        QCOMPARE(detail.tracks.at(2).likeStatus, QStringLiteral("INDIFFERENT"));
    }

    void testAlbumArtworkPreferenceOverVideoThumbnails()
    {
        // 1. isVideoThumbnailUrl detects ytimg and widescreen thumbs
        QVERIFY(InnertubeParser::isVideoThumbnailUrl(QStringLiteral("https://i.ytimg.com/vi/u2ah9tWTkmk/hqdefault.jpg")));
        QVERIFY(InnertubeParser::isVideoThumbnailUrl(QStringLiteral("https://i9.ytimg.com/vi/u2ah9tWTkmk/hq720.jpg")));
        QVERIFY(InnertubeParser::isVideoThumbnailUrl(QStringLiteral("https://lh3.googleusercontent.com/abc=w400-h225-l90-rj")));
        QVERIFY(!InnertubeParser::isVideoThumbnailUrl(QStringLiteral("https://yt3.googleusercontent.com/abc=w120-h120-l90-rj")));
        QVERIFY(!InnertubeParser::isVideoThumbnailUrl(QStringLiteral("https://lh3.googleusercontent.com/abc=s544-c-k-c0x00ffffff-no-rj")));

        // 2. parseNext selects ATV square album art over larger 16:9 ytimg frame, and unwraps playlistPanelVideoWrapperRenderer
        const QJsonObject omvThumb1{{QStringLiteral("url"), QStringLiteral("https://i.ytimg.com/vi/vid_mv/hqdefault.jpg")},
                                    {QStringLiteral("width"), 400},
                                    {QStringLiteral("height"), 225}};
        const QJsonObject atvThumbSq{{QStringLiteral("url"), QStringLiteral("https://yt3.googleusercontent.com/album_sq=w120-h120")},
                                     {QStringLiteral("width"), 120},
                                     {QStringLiteral("height"), 120}};

        auto makePanelVideo = [](const QString &vid, const QString &title, const QString &mvt, const QJsonArray &thumbs) {
            const QJsonObject mvc{{QStringLiteral("musicVideoType"), mvt}};
            const QJsonObject watchEp{
                {QStringLiteral("videoId"), vid},
                {QStringLiteral("watchEndpointMusicSupportedConfigs"),
                 QJsonObject{{QStringLiteral("watchEndpointMusicConfig"), mvc}}},
            };
            return QJsonObject{
                {QStringLiteral("videoId"), vid},
                {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), title}}}}}},
                {QStringLiteral("longBylineText"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Alex Warren")}}}}}},
                {QStringLiteral("thumbnail"), QJsonObject{{QStringLiteral("thumbnails"), thumbs}}},
                {QStringLiteral("navigationEndpoint"), QJsonObject{{QStringLiteral("watchEndpoint"), watchEp}}},
            };
        };

        const QJsonObject wrapperRenderer{
            {QStringLiteral("primaryRenderer"),
             QJsonObject{{QStringLiteral("playlistPanelVideoRenderer"),
                          makePanelVideo(QStringLiteral("omv_vid"), QStringLiteral("Ordinary"),
                                         QStringLiteral("MUSIC_VIDEO_TYPE_OMV"), QJsonArray{omvThumb1})}}},
            {QStringLiteral("counterpart"),
             QJsonArray{
                 QJsonObject{{QStringLiteral("counterpartRenderer"),
                              QJsonObject{{QStringLiteral("playlistPanelVideoRenderer"),
                                           makePanelVideo(QStringLiteral("atv_vid"), QStringLiteral("Ordinary"),
                                                          QStringLiteral("MUSIC_VIDEO_TYPE_ATV"),
                                                          QJsonArray{atvThumbSq, omvThumb1})}}}},
             }},
        };
        const QJsonObject nextPanel{
            {QStringLiteral("playlistId"), QStringLiteral("RDAMVM_TEST")},
            {QStringLiteral("contents"),
             QJsonArray{QJsonObject{{QStringLiteral("playlistPanelVideoWrapperRenderer"), wrapperRenderer}}}},
        };
        const QJsonObject nextTab{
            {QStringLiteral("tabRenderer"),
             QJsonObject{
                 {QStringLiteral("title"), QStringLiteral("Up next")},
                 {QStringLiteral("content"),
                  QJsonObject{{QStringLiteral("musicQueueRenderer"),
                               QJsonObject{{QStringLiteral("content"),
                                            QJsonObject{{QStringLiteral("playlistPanelRenderer"), nextPanel}}}}}}},
             }},
        };
        const QJsonObject nextRoot{
            {QStringLiteral("contents"),
             QJsonObject{{QStringLiteral("singleColumnMusicWatchNextResultsRenderer"),
                          QJsonObject{{QStringLiteral("tabbedRenderer"),
                                       QJsonObject{{QStringLiteral("watchNextTabbedResultsRenderer"),
                                                    QJsonObject{{QStringLiteral("tabs"), QJsonArray{nextTab}}}}}}}}}},
        };

        const NextQueueData nextData = InnertubeParser::parseNext(nextRoot);
        QCOMPARE(nextData.tracks.size(), 1);
        QCOMPARE(nextData.tracks.at(0).videoId, QStringLiteral("atv_vid"));
        QVERIFY(!nextData.tracks.at(0).isVideo);
        QCOMPARE(nextData.tracks.at(0).thumbnailUrl, QStringLiteral("https://yt3.googleusercontent.com/album_sq=w120-h120"));

        // 3. findBestOfficialAudioMatch upgrades clean Music Video -> Official Audio Song, and never downgrades explicit
        TrackItem mvClean;
        mvClean.videoId = QStringLiteral("u2ah9tWTkmk");
        mvClean.title = QStringLiteral("Ordinary");
        mvClean.artists = {ArtistRef{QStringLiteral("Alex Warren"), QString()}};
        mvClean.thumbnailUrl = QStringLiteral("https://i.ytimg.com/vi/u2ah9tWTkmk/hqdefault.jpg");
        mvClean.durationSeconds = 186;
        mvClean.isVideo = true;
        mvClean.isExplicit = false;

        TrackItem atvClean;
        atvClean.videoId = QStringLiteral("TR19QSL7WuQ");
        atvClean.title = QStringLiteral("Ordinary");
        atvClean.artists = {ArtistRef{QStringLiteral("Alex Warren"), QString()}};
        atvClean.thumbnailUrl = QStringLiteral("https://yt3.googleusercontent.com/ordinary_album=w120-h120");
        atvClean.durationSeconds = 186;
        atvClean.isVideo = false;
        atvClean.isExplicit = false;

        const auto upgradedMv = PlaybackController::findBestOfficialAudioMatch(mvClean, {atvClean}, true);
        QVERIFY(upgradedMv.has_value());
        QCOMPARE(upgradedMv->videoId, QStringLiteral("TR19QSL7WuQ"));
        QCOMPARE(upgradedMv->thumbnailUrl, QStringLiteral("https://yt3.googleusercontent.com/ordinary_album=w120-h120"));

        // Clean non-video track should NOT redundantly switch to another clean non-video track
        TrackItem otherAtvClean = atvClean;
        otherAtvClean.videoId = QStringLiteral("OTHER_CLEAN");
        QVERIFY(!PlaybackController::findBestOfficialAudioMatch(atvClean, {otherAtvClean}, true).has_value());

        // Explicit MV should NOT downgrade to a clean ATV
        TrackItem mvExplicit = mvClean;
        mvExplicit.isExplicit = true;
        QVERIFY(!PlaybackController::findBestOfficialAudioMatch(mvExplicit, {atvClean}, true).has_value());
    }

    void testSongCreditsAndTopicDescriptionParsing()
    {
        // 1. parseNext extracts creditsBrowseId from "View song credits" menuNavigationItemRenderer
        const QJsonObject creditMenuItem{
            {QStringLiteral("menuNavigationItemRenderer"),
             QJsonObject{
                 {QStringLiteral("text"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("View song credits")}}}}}},
                 {QStringLiteral("icon"), QJsonObject{{QStringLiteral("iconType"), QStringLiteral("PEOPLE_GROUP")}}},
                 {QStringLiteral("navigationEndpoint"),
                  QJsonObject{{QStringLiteral("browseEndpoint"),
                               QJsonObject{{QStringLiteral("browseId"), QStringLiteral("MPTC9qnqYL0eNNI")}}}}},
             }},
        };
        const QJsonObject panelVideo{
            {QStringLiteral("videoId"), QStringLiteral("9qnqYL0eNNI")},
            {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Yellow")}}}}}},
            {QStringLiteral("menu"),
             QJsonObject{{QStringLiteral("menuRenderer"),
                          QJsonObject{{QStringLiteral("items"), QJsonArray{creditMenuItem}}}}}},
        };
        const QJsonObject nextPanel{
            {QStringLiteral("playlistId"), QStringLiteral("RDAMVM9qnqYL0eNNI")},
            {QStringLiteral("contents"),
             QJsonArray{QJsonObject{{QStringLiteral("playlistPanelVideoRenderer"), panelVideo}}}},
        };
        const QJsonObject nextTab{
            {QStringLiteral("tabRenderer"),
             QJsonObject{{QStringLiteral("content"),
                          QJsonObject{{QStringLiteral("musicQueueRenderer"),
                                       QJsonObject{{QStringLiteral("content"),
                                                    QJsonObject{{QStringLiteral("playlistPanelRenderer"), nextPanel}}}}}}}}},
        };
        const QJsonObject nextRoot{
            {QStringLiteral("contents"),
             QJsonObject{{QStringLiteral("singleColumnMusicWatchNextResultsRenderer"),
                          QJsonObject{{QStringLiteral("tabbedRenderer"),
                                       QJsonObject{{QStringLiteral("watchNextTabbedResultsRenderer"),
                                                    QJsonObject{{QStringLiteral("tabs"), QJsonArray{nextTab}}}}}}}}}},
        };
        const NextQueueData nextRes = InnertubeParser::parseNext(nextRoot);
        QCOMPARE(nextRes.creditsBrowseId, QStringLiteral("MPTC9qnqYL0eNNI"));

        // 2. parseCredits parses dismissableDialogRenderer multi-line sections & year
        auto makeSection = [](const QString &role, const QJsonArray &subRuns) {
            return QJsonObject{
                {QStringLiteral("dismissableDialogContentSectionRenderer"),
                 QJsonObject{
                     {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), role}}}}}},
                     {QStringLiteral("subtitle"), QJsonObject{{QStringLiteral("runs"), subRuns}}},
                 }},
            };
        };
        const QJsonObject creditsDialog{
            {QStringLiteral("title"), QStringLiteral("Song credits")},
            {QStringLiteral("sections"),
             QJsonArray{
                 makeSection(QStringLiteral("Performed by"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Coldplay")}}}),
                 makeSection(QStringLiteral("Produced by"),
                             QJsonArray{
                                 QJsonObject{{QStringLiteral("text"), QStringLiteral("Ken Nelson")}},
                                 QJsonObject{{QStringLiteral("text"), QStringLiteral("\n")}},
                                 QJsonObject{{QStringLiteral("text"), QStringLiteral("Coldplay")}},
                             }),
                 makeSection(QStringLiteral("Music metadata provided by"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Parlophone UK")}}}),
             }},
            {QStringLiteral("metadata"),
             QJsonObject{{QStringLiteral("musicMultiRowListItemRenderer"),
                          QJsonObject{
                              {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Yellow")}}}}}},
                              {QStringLiteral("secondTitle"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Song • 2000")}}}}}},
                          }}}},
        };
        const QJsonObject creditsRoot{
            {QStringLiteral("onResponseReceivedActions"),
             QJsonArray{QJsonObject{{QStringLiteral("openPopupAction"),
                                     QJsonObject{{QStringLiteral("popup"),
                                                  QJsonObject{{QStringLiteral("dismissableDialogRenderer"), creditsDialog}}}}}}}},
        };
        const CreditsData ytmCredits = InnertubeParser::parseCredits(creditsRoot);
        QCOMPARE(ytmCredits.title, QStringLiteral("Yellow"));
        QCOMPARE(ytmCredits.source, QStringLiteral("YouTube Music Credits"));
        QCOMPARE(ytmCredits.entries.size(), 4);
        QCOMPARE(ytmCredits.entries.at(0), TrackCredit({QStringLiteral("Performed by"), QStringLiteral("Coldplay")}));
        QCOMPARE(ytmCredits.entries.at(1), TrackCredit({QStringLiteral("Produced by"), QStringLiteral("Ken Nelson, Coldplay")}));
        QCOMPARE(ytmCredits.entries.at(2), TrackCredit({QStringLiteral("Source / Label"), QStringLiteral("Parlophone UK")}));
        QCOMPARE(ytmCredits.entries.at(3), TrackCredit({QStringLiteral("Release Date"), QStringLiteral("2000")}));

        // 3. parseTopicDescriptionCredits parses YouTube Topic auto-generated description cleanly
        const QString topicDesc = QStringLiteral(
            "Provided to YouTube by Roc-A-Fella Records\n\n"
            "I Wonder · Kanye West\n\n"
            "Graduation\n\n"
            "℗ 2007 UMG Recordings, Inc.\n\n"
            "Released on: 2007-09-11\n\n"
            "Producer: Kanye West\n"
            "Associated Performer: Kanye West\n"
            "Composer: Kanye West\n"
            "Composer: Labi Siffre\n"
            "Lyricist: Kanye West\n\n"
            "Auto-generated by YouTube.");
        const CreditsData topicCredits = InnertubeParser::parseTopicDescriptionCredits(
            topicDesc, QStringLiteral("I Wonder"), QStringLiteral("Kanye West"), QStringLiteral("Graduation"),
            QStringLiteral("Kanye West - Topic"), QStringLiteral("2007-09-11"));
        QCOMPARE(topicCredits.title, QStringLiteral("I Wonder"));
        QCOMPARE(topicCredits.source, QStringLiteral("YouTube Topic Credits"));
        QCOMPARE(topicCredits.entries.at(0), TrackCredit({QStringLiteral("Source / Label"), QStringLiteral("Roc-A-Fella Records")}));
        QCOMPARE(topicCredits.entries.at(1), TrackCredit({QStringLiteral("Release Date"), QStringLiteral("2007-09-11")}));
        QCOMPARE(topicCredits.entries.at(2), TrackCredit({QStringLiteral("Produced by"), QStringLiteral("Kanye West")}));
        QCOMPARE(topicCredits.entries.at(3), TrackCredit({QStringLiteral("Performed by"), QStringLiteral("Kanye West")}));
        QCOMPARE(topicCredits.entries.at(4), TrackCredit({QStringLiteral("Written by"), QStringLiteral("Kanye West, Labi Siffre")}));
        QCOMPARE(topicCredits.entries.at(5), TrackCredit({QStringLiteral("Album"), QStringLiteral("Graduation")}));
    }

    void testParseSearchOrdersShelvesSeparatesVideosAndDeduplicatesTopResult()
    {
        auto makeBrowseShelf = [](const QString &title, const QString &itemTitle, const QString &browseId, const QString &pageType) {
            return QJsonObject{
                {QStringLiteral("musicShelfRenderer"),
                 QJsonObject{
                     {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), title}}}}}},
                     {QStringLiteral("contents"),
                      QJsonArray{QJsonObject{{QStringLiteral("musicResponsiveListItemRenderer"),
                                              QJsonObject{{QStringLiteral("navigationEndpoint"),
                                                           QJsonObject{{QStringLiteral("browseEndpoint"),
                                                                        QJsonObject{
                                                                            {QStringLiteral("browseId"), browseId},
                                                                            {QStringLiteral("browseEndpointContextSupportedConfigs"),
                                                                             QJsonObject{{QStringLiteral("browseEndpointContextMusicConfig"),
                                                                                          QJsonObject{{QStringLiteral("pageType"), pageType}}}}},
                                                                        }}}},
                                                          {QStringLiteral("flexColumns"),
                                                           QJsonArray{QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"),
                                                                                   QJsonObject{{QStringLiteral("text"),
                                                                                                QJsonObject{{QStringLiteral("runs"),
                                                                                                             QJsonArray{QJsonObject{{QStringLiteral("text"), itemTitle}}}}}}}}}}}}}}}},
                 }},
            };
        };

        auto makeTrackItemJson = [](const QString &title, const QString &artist, const QString &videoId, const QString &mvType, bool explicitBadge) {
            QJsonObject obj{
                {QStringLiteral("playlistItemData"), QJsonObject{{QStringLiteral("videoId"), videoId}}},
                {QStringLiteral("flexColumns"),
                 QJsonArray{
                     QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"),
                                  QJsonObject{{QStringLiteral("text"),
                                               QJsonObject{{QStringLiteral("runs"),
                                                            QJsonArray{QJsonObject{
                                                                {QStringLiteral("text"), title},
                                                                {QStringLiteral("navigationEndpoint"),
                                                                 QJsonObject{{QStringLiteral("watchEndpoint"),
                                                                              QJsonObject{
                                                                                  {QStringLiteral("videoId"), videoId},
                                                                                  {QStringLiteral("watchEndpointMusicSupportedConfigs"),
                                                                                   QJsonObject{{QStringLiteral("watchEndpointMusicConfig"),
                                                                                                QJsonObject{{QStringLiteral("musicVideoType"), mvType}}}}},
                                                                              }}}},
                                                            }}}}}}}},
                     QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"),
                                  QJsonObject{{QStringLiteral("text"),
                                               QJsonObject{{QStringLiteral("runs"),
                                                            QJsonArray{QJsonObject{{QStringLiteral("text"), artist}}}}}}}}},
                 }},
            };
            if (explicitBadge) {
                obj.insert(QStringLiteral("badges"),
                           QJsonArray{QJsonObject{{QStringLiteral("musicInlineBadgeRenderer"),
                                                   QJsonObject{{QStringLiteral("icon"), QJsonObject{{QStringLiteral("iconType"), QStringLiteral("MUSIC_EXPLICIT_BADGE")}}}}}}});
            }
            return QJsonObject{{QStringLiteral("musicResponsiveListItemRenderer"), obj}};
        };

        const QJsonObject topCard{
            {QStringLiteral("musicCardShelfRenderer"),
             QJsonObject{
                 {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Runaway")}}}}}},
                 {QStringLiteral("subtitle"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Song • Kanye West")}}}}}},
                 {QStringLiteral("onTap"),
                  QJsonObject{{QStringLiteral("watchEndpoint"),
                               QJsonObject{
                                   {QStringLiteral("videoId"), QStringLiteral("vid_top")},
                                   {QStringLiteral("watchEndpointMusicSupportedConfigs"),
                                    QJsonObject{{QStringLiteral("watchEndpointMusicConfig"),
                                                 QJsonObject{{QStringLiteral("musicVideoType"), QStringLiteral("MUSIC_VIDEO_TYPE_ATV")}}}}},
                               }}}},
                 {QStringLiteral("contents"),
                  QJsonArray{makeTrackItemJson(QStringLiteral("Runaway"), QStringLiteral("Kanye West"), QStringLiteral("vid_top"), QStringLiteral("MUSIC_VIDEO_TYPE_ATV"), true)}},
             }},
        };

        const QJsonObject songsShelf{
            {QStringLiteral("musicShelfRenderer"),
             QJsonObject{
                 {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Songs")}}}}}},
                 {QStringLiteral("continuations"),
                  QJsonArray{QJsonObject{{QStringLiteral("nextContinuationData"),
                                          QJsonObject{{QStringLiteral("continuation"), QStringLiteral("cont_songs_2")}}}}}},
                 {QStringLiteral("contents"),
                  QJsonArray{
                      makeTrackItemJson(QStringLiteral("Runaway"), QStringLiteral("Kanye West"), QStringLiteral("vid_top"), QStringLiteral("MUSIC_VIDEO_TYPE_ATV"), true),
                      makeTrackItemJson(QStringLiteral("POWER"), QStringLiteral("Kanye West"), QStringLiteral("vid_pwr_mv"), QStringLiteral("MUSIC_VIDEO_TYPE_OMV"), false),
                      makeTrackItemJson(QStringLiteral("POWER"), QStringLiteral("Kanye West"), QStringLiteral("vid_pwr_song"), QStringLiteral("MUSIC_VIDEO_TYPE_ATV"), true),
                  }},
             }},
        };

        const QJsonObject videosShelf{
            {QStringLiteral("musicShelfRenderer"),
             QJsonObject{
                 {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Videos")}}}}}},
                 {QStringLiteral("contents"),
                  QJsonArray{
                      makeTrackItemJson(QStringLiteral("Stronger"), QStringLiteral("Kanye West"), QStringLiteral("vid_stronger_mv"), QStringLiteral("MUSIC_VIDEO_TYPE_OMV"), false),
                  }},
             }},
        };

        const QJsonObject root{
            {QStringLiteral("contents"),
             QJsonObject{{QStringLiteral("tabbedSearchResultsRenderer"),
                          QJsonObject{{QStringLiteral("tabs"),
                                       QJsonArray{QJsonObject{{QStringLiteral("tabRenderer"),
                                                               QJsonObject{
                                                                   {QStringLiteral("selected"), true},
                                                                   {QStringLiteral("content"),
                                                                    QJsonObject{{QStringLiteral("sectionListRenderer"),
                                                                                 QJsonObject{{QStringLiteral("contents"),
                                                                                              QJsonArray{
                                                                                                  topCard,
                                                                                                  makeBrowseShelf(QStringLiteral("Community playlists"), QStringLiteral("Ye Essentials"), QStringLiteral("VLPL_ye"), QStringLiteral("MUSIC_PAGE_TYPE_PLAYLIST")),
                                                                                                  makeBrowseShelf(QStringLiteral("Artists"), QStringLiteral("Kanye West"), QStringLiteral("UC_ye"), QStringLiteral("MUSIC_PAGE_TYPE_ARTIST")),
                                                                                                  songsShelf,
                                                                                                  makeBrowseShelf(QStringLiteral("Albums"), QStringLiteral("My Beautiful Dark Twisted Fantasy"), QStringLiteral("MPREb_mbdtf"), QStringLiteral("MUSIC_PAGE_TYPE_ALBUM")),
                                                                                                  videosShelf,
                                                                                              }}}}}}},
                                                               }}}}}}}},
        };

        const SearchResultsData res = InnertubeParser::parseSearch(root);
        QVERIFY(res.hasTopResult);
        QCOMPARE(res.topResult.videoId, QStringLiteral("vid_top"));
        QCOMPARE(res.continuation, QStringLiteral("cont_songs_2"));

        // Duplicate Top Result is removed from Songs list; explicit official audio wins for POWER
        QCOMPARE(res.tracks.size(), 1);
        QCOMPARE(res.tracks.first().videoId, QStringLiteral("vid_pwr_song"));

        // Videos shelf is separated cleanly into videoTracks
        QCOMPARE(res.videoTracks.size(), 1);
        QCOMPARE(res.videoTracks.first().videoId, QStringLiteral("vid_stronger_mv"));
        QVERIFY(res.videoTracks.first().isVideo);

        // Shelves are ordered deterministically: Albums -> Artists -> Playlists
        QCOMPARE(res.shelves.size(), 3);
        QCOMPARE(res.shelves.at(0).title, QStringLiteral("Albums"));
        QCOMPARE(res.shelves.at(1).title, QStringLiteral("Artists"));
        QCOMPARE(res.shelves.at(2).title, QStringLiteral("Community playlists"));
    }

    void testParseSearchMusicShelfContinuation()
    {
        const QJsonObject root{
            {QStringLiteral("continuationContents"),
             QJsonObject{{QStringLiteral("musicShelfContinuation"),
                          QJsonObject{
                              {QStringLiteral("continuations"),
                               QJsonArray{QJsonObject{{QStringLiteral("nextContinuationData"),
                                                       QJsonObject{{QStringLiteral("continuation"), QStringLiteral("cont_page_3")}}}}}},
                              {QStringLiteral("contents"),
                               QJsonArray{QJsonObject{{QStringLiteral("musicResponsiveListItemRenderer"),
                                                       QJsonObject{
                                                           {QStringLiteral("playlistItemData"), QJsonObject{{QStringLiteral("videoId"), QStringLiteral("vid_cont_1")}}},
                                                           {QStringLiteral("flexColumns"),
                                                            QJsonArray{QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"),
                                                                                    QJsonObject{{QStringLiteral("text"),
                                                                                                 QJsonObject{{QStringLiteral("runs"),
                                                                                                              QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Continuation Song")}}}}}}}}}}},
                                                       }}}}},
                          }}}},
        };

        const SearchResultsData res = InnertubeParser::parseSearch(root);
        QCOMPARE(res.continuation, QStringLiteral("cont_page_3"));
        QCOMPARE(res.tracks.size(), 1);
        QCOMPARE(res.tracks.first().videoId, QStringLiteral("vid_cont_1"));
    }

    void testParseFlatItemSectionSearchAndCardGuard()
    {
        auto wrapItemSection = [](const QJsonObject &innerObj) {
            return QJsonObject{
                {QStringLiteral("itemSectionRenderer"),
                 QJsonObject{{QStringLiteral("contents"), QJsonArray{innerObj}}}},
            };
        };

        auto makeRliTrack = [](const QString &title, const QString &kindTag, const QString &artist,
                               const QString &videoId, const QString &mvType) {
            return QJsonObject{
                {QStringLiteral("musicResponsiveListItemRenderer"),
                 QJsonObject{
                     {QStringLiteral("overlay"),
                      QJsonObject{{QStringLiteral("musicItemThumbnailOverlayRenderer"),
                                   QJsonObject{{QStringLiteral("content"),
                                                QJsonObject{{QStringLiteral("musicPlayButtonRenderer"),
                                                             QJsonObject{{QStringLiteral("playNavigationEndpoint"),
                                                                          QJsonObject{{QStringLiteral("watchEndpoint"),
                                                                                       QJsonObject{
                                                                                           {QStringLiteral("videoId"), videoId},
                                                                                           {QStringLiteral("watchEndpointMusicSupportedConfigs"),
                                                                                            QJsonObject{{QStringLiteral("watchEndpointMusicConfig"),
                                                                                                         QJsonObject{{QStringLiteral("musicVideoType"), mvType}}}}},
                                                                                       }}}}}}}}}}}},
                     {QStringLiteral("flexColumns"),
                      QJsonArray{
                          QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"),
                                       QJsonObject{{QStringLiteral("text"),
                                                    QJsonObject{{QStringLiteral("runs"),
                                                                 QJsonArray{QJsonObject{{QStringLiteral("text"), title}}}}}}}}},
                          QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"),
                                       QJsonObject{{QStringLiteral("text"),
                                                    QJsonObject{{QStringLiteral("runs"),
                                                                 QJsonArray{
                                                                     QJsonObject{{QStringLiteral("text"), kindTag}},
                                                                     QJsonObject{{QStringLiteral("text"), QStringLiteral(" • ")}},
                                                                     QJsonObject{{QStringLiteral("text"), artist}},
                                                                 }}}}}}},
                      }},
                 }},
            };
        };

        auto makeRliBrowse = [](const QString &title, const QString &kindTag, const QString &subText,
                                const QString &browseId, const QString &pageType) {
            return QJsonObject{
                {QStringLiteral("musicResponsiveListItemRenderer"),
                 QJsonObject{
                     {QStringLiteral("navigationEndpoint"),
                      QJsonObject{{QStringLiteral("browseEndpoint"),
                                   QJsonObject{
                                       {QStringLiteral("browseId"), browseId},
                                       {QStringLiteral("browseEndpointContextSupportedConfigs"),
                                        QJsonObject{{QStringLiteral("browseEndpointContextMusicConfig"),
                                                     QJsonObject{{QStringLiteral("pageType"), pageType}}}}},
                                   }}}},
                     {QStringLiteral("flexColumns"),
                      QJsonArray{
                          QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"),
                                       QJsonObject{{QStringLiteral("text"),
                                                    QJsonObject{{QStringLiteral("runs"),
                                                                 QJsonArray{QJsonObject{{QStringLiteral("text"), title}}}}}}}}},
                          QJsonObject{{QStringLiteral("musicResponsiveListItemFlexColumnRenderer"),
                                       QJsonObject{{QStringLiteral("text"),
                                                    QJsonObject{{QStringLiteral("runs"),
                                                                 QJsonArray{
                                                                     QJsonObject{{QStringLiteral("text"), kindTag}},
                                                                     QJsonObject{{QStringLiteral("text"), QStringLiteral(" • ")}},
                                                                     QJsonObject{{QStringLiteral("text"), subText}},
                                                                 }}}}}}},
                      }},
                 }},
            };
        };

        const QJsonObject aboutSection = wrapItemSection(QJsonObject{
            {QStringLiteral("messageRenderer"), QJsonObject{{QStringLiteral("text"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("About these results")}}}}}}}},
        });
        const QJsonObject primaryCard{
            {QStringLiteral("musicCardShelfRenderer"),
             QJsonObject{
                 {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Wake Up, Get Up, Get Out There")}}}}}},
                 {QStringLiteral("subtitle"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Song • Lyn")}}}}}},
                 {QStringLiteral("onTap"),
                  QJsonObject{{QStringLiteral("watchEndpoint"),
                               QJsonObject{
                                   {QStringLiteral("videoId"), QStringLiteral("azNG-AU0eGg")},
                                   {QStringLiteral("watchEndpointMusicSupportedConfigs"),
                                    QJsonObject{{QStringLiteral("watchEndpointMusicConfig"),
                                                 QJsonObject{{QStringLiteral("musicVideoType"), QStringLiteral("MUSIC_VIDEO_TYPE_ATV")}}}}},
                               }}}},
             }},
        };
        const QJsonObject secondaryCard{
            {QStringLiteral("musicCardShelfRenderer"),
             QJsonObject{
                 {QStringLiteral("title"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Full Moon Full Life")}}}}}},
                 {QStringLiteral("subtitle"), QJsonObject{{QStringLiteral("runs"), QJsonArray{QJsonObject{{QStringLiteral("text"), QStringLiteral("Song • Azumi Takahashi")}}}}}},
                 {QStringLiteral("onTap"),
                  QJsonObject{{QStringLiteral("watchEndpoint"),
                               QJsonObject{
                                   {QStringLiteral("videoId"), QStringLiteral("hWhgrA2dhrk")},
                                   {QStringLiteral("watchEndpointMusicSupportedConfigs"),
                                    QJsonObject{{QStringLiteral("watchEndpointMusicConfig"),
                                                 QJsonObject{{QStringLiteral("musicVideoType"), QStringLiteral("MUSIC_VIDEO_TYPE_ATV")}}}}},
                               }}}},
             }},
        };

        const QJsonArray contents{
            aboutSection,
            primaryCard,
            wrapItemSection(makeRliTrack(QStringLiteral("Last Surprise"), QStringLiteral("Song"), QStringLiteral("Lyn"), QStringLiteral("ZNGqBDRJgvo"), QStringLiteral("MUSIC_VIDEO_TYPE_ATV"))),
            wrapItemSection(makeRliTrack(QStringLiteral("Persona 5 Opening"), QStringLiteral("Video"), QStringLiteral("MeriStation"), QStringLiteral("0jm8nnHqx80"), QStringLiteral("MUSIC_VIDEO_TYPE_UGC"))),
            wrapItemSection(makeRliTrack(QStringLiteral("Morning Affirmations"), QStringLiteral("Episode"), QStringLiteral("Podcaster"), QStringLiteral("pod_ep_1"), QStringLiteral("MUSIC_VIDEO_TYPE_PODCAST_EPISODE"))),
            wrapItemSection(makeRliBrowse(QStringLiteral("PERSONA5 ORIGINAL SOUNDTRACK"), QStringLiteral("Album"), QStringLiteral("ATLUS Sound Team"), QStringLiteral("MPREb_Zk6wFf5XJyi"), QStringLiteral("MUSIC_PAGE_TYPE_ALBUM"))),
            wrapItemSection(makeRliBrowse(QStringLiteral("Lyn"), QStringLiteral("Artist"), QStringLiteral("64K subscribers"), QStringLiteral("UCJDvRiWvolEhRLPAVoOzGTA"), QStringLiteral("MUSIC_PAGE_TYPE_ARTIST"))),
            wrapItemSection(makeRliBrowse(QStringLiteral("SomeUser"), QStringLiteral("Profile"), QStringLiteral("@someuser"), QStringLiteral("UC_user_channel_id"), QStringLiteral("MUSIC_PAGE_TYPE_USER_CHANNEL"))),
            wrapItemSection(makeRliBrowse(QStringLiteral("PERSONA Series"), QStringLiteral("Playlist"), QStringLiteral("YouTube Music"), QStringLiteral("VLRDCLAK5uy_persona"), QStringLiteral("MUSIC_PAGE_TYPE_PLAYLIST"))),
            wrapItemSection(makeRliBrowse(QStringLiteral("The Smugsy Show"), QStringLiteral("Podcast"), QStringLiteral("Smugsy"), QStringLiteral("MPSP_podcast_show"), QStringLiteral("MUSIC_PAGE_TYPE_PODCAST_SHOW_DETAIL_PAGE"))),
            secondaryCard,
        };

        const QJsonObject root{
            {QStringLiteral("contents"),
             QJsonObject{{QStringLiteral("tabbedSearchResultsRenderer"),
                          QJsonObject{{QStringLiteral("tabs"),
                                       QJsonArray{QJsonObject{{QStringLiteral("tabRenderer"),
                                                               QJsonObject{
                                                                   {QStringLiteral("selected"), true},
                                                                   {QStringLiteral("content"),
                                                                    QJsonObject{{QStringLiteral("sectionListRenderer"),
                                                                                 QJsonObject{{QStringLiteral("contents"), contents}}}}},
                                                               }}}}}}}}},
        };

        const SearchResultsData res = InnertubeParser::parseSearch(root);
        QVERIFY(res.hasTopResult);
        QCOMPARE(res.topResult.videoId, QStringLiteral("azNG-AU0eGg"));
        QCOMPARE(res.topResult.title, QStringLiteral("Wake Up, Get Up, Get Out There"));

        // Songs include Last Surprise + secondaryCard song (Full Moon Full Life), not podcast episode
        QCOMPARE(res.tracks.size(), 2);
        QCOMPARE(res.tracks.at(0).videoId, QStringLiteral("ZNGqBDRJgvo"));
        QCOMPARE(res.tracks.at(1).videoId, QStringLiteral("hWhgrA2dhrk"));

        // Videos include Persona 5 Opening
        QCOMPARE(res.videoTracks.size(), 1);
        QCOMPARE(res.videoTracks.first().videoId, QStringLiteral("0jm8nnHqx80"));
        QVERIFY(res.videoTracks.first().isVideo);

        // Shelves include Albums -> Artists (excluding Profile) -> Playlists (excluding Podcast show)
        QCOMPARE(res.shelves.size(), 3);
        QCOMPARE(res.shelves.at(0).title, QStringLiteral("Albums"));
        QCOMPARE(res.shelves.at(0).items.size(), 1);
        QCOMPARE(res.shelves.at(0).items.first().browseId, QStringLiteral("MPREb_Zk6wFf5XJyi"));
        QCOMPARE(res.shelves.at(1).title, QStringLiteral("Artists"));
        QCOMPARE(res.shelves.at(1).items.size(), 1);
        QCOMPARE(res.shelves.at(1).items.first().browseId, QStringLiteral("UCJDvRiWvolEhRLPAVoOzGTA"));
        QCOMPARE(res.shelves.at(2).title, QStringLiteral("Playlists"));
        QCOMPARE(res.shelves.at(2).items.size(), 1);
        QCOMPARE(res.shelves.at(2).items.first().browseId, QStringLiteral("VLRDCLAK5uy_persona"));

        // parseSearchAllTracks also unwraps itemSectionRenderer and skips podcast episodes
        const QList<TrackItem> allTracks = InnertubeParser::parseSearchAllTracks(root);
        QCOMPARE(allTracks.size(), 4);
        for (const TrackItem &t : allTracks) {
            QVERIFY(t.videoId != QStringLiteral("pod_ep_1"));
        }
    }

    void testParseNextPopulatesAlbumAndArtistFromMenuFallback()
    {
        const QByteArray nextRaw = R"json({
          "contents": {
            "singleColumnMusicWatchNextResultsRenderer": {
              "tabbedRenderer": {
                "watchNextTabbedResultsRenderer": {
                  "tabs": [{
                    "tabRenderer": {
                      "content": {
                        "musicQueueRenderer": {
                          "content": {
                            "playlistPanelRenderer": {
                              "contents": [{
                                "playlistPanelVideoRenderer": {
                                  "videoId": "azNG-AU0eGg",
                                  "title": { "runs": [{ "text": "Wake Up, Get Up, Get Out There" }] },
                                  "longBylineText": {
                                    "runs": [
                                      { "text": "Lyn" },
                                      { "text": " • " },
                                      { "text": "PERSONA5 ORIGINAL SOUNDTRACK" }
                                    ]
                                  },
                                  "menu": {
                                    "menuRenderer": {
                                      "items": [
                                        {
                                          "menuNavigationItemRenderer": {
                                            "text": { "runs": [{ "text": "Go to album" }] },
                                            "navigationEndpoint": {
                                              "browseEndpoint": {
                                                "browseId": "MPREb_Zk6wFf5XJyi",
                                                "browseEndpointContextSupportedConfigs": {
                                                  "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ALBUM" }
                                                }
                                              }
                                            }
                                          }
                                        },
                                        {
                                          "menuNavigationItemRenderer": {
                                            "text": { "runs": [{ "text": "Go to artist" }] },
                                            "navigationEndpoint": {
                                              "browseEndpoint": {
                                                "browseId": "UCJDvRiWvolEhRLPAVoOzGTA",
                                                "browseEndpointContextSupportedConfigs": {
                                                  "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ARTIST" }
                                                }
                                              }
                                            }
                                          }
                                        }
                                      ]
                                    }
                                  }
                                }
                              }]
                            }
                          }
                        }
                      }
                    }
                  }]
                }
              }
            }
          }
        })json";

        const NextQueueData nextData = InnertubeParser::parseNext(QJsonDocument::fromJson(nextRaw).object());
        QCOMPARE(nextData.tracks.size(), 1);
        const TrackItem &t = nextData.tracks.first();
        QCOMPARE(t.album.browseId, QStringLiteral("MPREb_Zk6wFf5XJyi"));
        QCOMPARE(t.artists.size(), 1);
        QCOMPARE(t.artists.first().browseId, QStringLiteral("UCJDvRiWvolEhRLPAVoOzGTA"));
    }

    void testLikedPlaylistVllmAndContinuations()
    {
        const QByteArray vllmRaw = R"json({
          "contents": {
            "twoColumnBrowseResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "content": {
                    "sectionListRenderer": {
                      "contents": [{
                        "musicResponsiveHeaderRenderer": {
                          "title": { "runs": [{ "text": "Liked Music" }] },
                          "straplineTextOne": { "runs": [{ "text": "Playlist Owner Name" }] },
                          "subtitle": { "runs": [{ "text": "Auto playlist" }] }
                        }
                      }]
                    }
                  }
                }
              }],
              "secondaryContents": {
                "sectionListRenderer": {
                  "contents": [{
                    "musicPlaylistShelfRenderer": {
                      "playlistId": "LM",
                      "contents": [
                        {
                          "musicResponsiveListItemRenderer": {
                            "playlistItemData": { "videoId": "vid_liked_1" },
                            "flexColumns": [
                              { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Track One" }] } } },
                              { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "3:10" }] } } }
                            ]
                          }
                        },
                        {
                          "continuationItemRenderer": {
                            "continuationEndpoint": {
                              "continuationCommand": { "token": "VLLM_CONT_1" }
                            }
                          }
                        }
                      ]
                    }
                  }]
                }
              }
            }
          }
        })json";

        const BrowseDetailData vllm = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(vllmRaw).object(), QStringLiteral("VLLM"));
        QVERIFY(vllm.isPlaylist);
        QCOMPARE(vllm.playlistId, QStringLiteral("LM"));
        QCOMPARE(vllm.continuation, QStringLiteral("VLLM_CONT_1"));
        QCOMPARE(vllm.tracks.size(), 1);
        QCOMPARE(vllm.tracks.first().likeStatus, QStringLiteral("LIKE"));
        QVERIFY(vllm.tracks.first().artists.isEmpty());

        const QByteArray appendRaw = R"json({
          "onResponseReceivedActions": [{
            "appendContinuationItemsAction": {
              "continuationItems": [
                {
                  "musicResponsiveListItemRenderer": {
                    "playlistItemData": { "videoId": "vid_liked_2" },
                    "flexColumns": [
                      { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Track Two" }] } } },
                      { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Artist Two" }] } } }
                    ]
                  }
                },
                {
                  "continuationItemRenderer": {
                    "continuationEndpoint": {
                      "continuationCommand": { "token": "VLLM_CONT_2" }
                    }
                  }
                }
              ]
            }
          }]
        })json";

        const BrowseDetailData vllmPage2 = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(appendRaw).object(), QStringLiteral("VLLM"));
        QCOMPARE(vllmPage2.tracks.size(), 1);
        QCOMPARE(vllmPage2.tracks.first().videoId, QStringLiteral("vid_liked_2"));
        QCOMPARE(vllmPage2.tracks.first().likeStatus, QStringLiteral("LIKE"));
        QCOMPARE(vllmPage2.continuation, QStringLiteral("VLLM_CONT_2"));

        const QByteArray librarySongsRaw = R"json({
          "contents": {
            "singleColumnBrowseResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "selected": true,
                  "content": {
                    "sectionListRenderer": {
                      "contents": [{
                        "musicShelfRenderer": {
                          "contents": [{
                            "musicResponsiveListItemRenderer": {
                              "playlistItemData": { "videoId": "vid_album_only" },
                              "flexColumns": [
                                { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Album Track" }] } } },
                                { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Album Artist" }] } } }
                              ]
                            }
                          }]
                        }
                      }]
                    }
                  }
                }
              }]
            }
          }
        })json";

        const BrowseDetailData libSongs = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(librarySongsRaw).object(), QStringLiteral("FEmusic_liked_videos"));
        QCOMPARE(libSongs.tracks.size(), 1);
        QCOMPARE(libSongs.tracks.first().likeStatus, QStringLiteral("INDIFFERENT"));
    }

    void testQueueMetadataAndUnknownDurationFormatting()
    {
        const QByteArray queueRaw = R"json({
          "queueDatas": [
            {
              "content": {
                "playlistPanelVideoRenderer": {
                  "videoId": "vid_direct_1",
                  "title": { "runs": [{ "text": "Big Poppa (2005 Remaster)" }] },
                  "lengthText": { "runs": [{ "text": "4:13" }] },
                  "longBylineText": {
                    "runs": [
                      { "text": "The Notorious B.I.G.", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_big" } } },
                      { "text": " • " },
                      { "text": "Ready to Die", "navigationEndpoint": { "browseEndpoint": { "browseId": "MPREb_rtd" } } },
                      { "text": " • " },
                      { "text": "1994" }
                    ]
                  }
                }
              }
            },
            {
              "content": {
                "playlistPanelVideoWrapperRenderer": {
                  "primaryRenderer": {
                    "playlistPanelVideoRenderer": {
                      "videoId": "vid_wrapped_2",
                      "title": { "runs": [{ "text": "Hypnotize" }] },
                      "lengthText": { "runs": [{ "text": "3:50" }] },
                      "longBylineText": {
                        "runs": [
                          { "text": "The Notorious B.I.G.", "navigationEndpoint": { "browseEndpoint": { "browseId": "UC_big" } } },
                          { "text": " • " },
                          { "text": "Life After Death", "navigationEndpoint": { "browseEndpoint": { "browseId": "MPREb_lad" } } }
                        ]
                      }
                    }
                  }
                }
              }
            }
          ]
        })json";

        const QList<TrackItem> parsed = InnertubeParser::parseQueueMetadata(QJsonDocument::fromJson(queueRaw).object());
        QCOMPARE(parsed.size(), 2);
        QCOMPARE(parsed[0].videoId, QStringLiteral("vid_direct_1"));
        QCOMPARE(parsed[0].durationSeconds, 253);
        QCOMPARE(parsed[0].durationText, QStringLiteral("4:13"));
        QCOMPARE(parsed[0].album.title, QStringLiteral("Ready to Die"));
        QCOMPARE(parsed[1].videoId, QStringLiteral("vid_wrapped_2"));
        QCOMPARE(parsed[1].durationSeconds, 230);
        QCOMPARE(parsed[1].durationText, QStringLiteral("3:50"));
        QCOMPARE(parsed[1].album.browseId, QStringLiteral("MPREb_lad"));

        TrackItem unknownDur;
        unknownDur.videoId = QStringLiteral("vid_unknown");
        unknownDur.title = QStringLiteral("Unknown Length Track");
        QCOMPARE(unknownDur.toVariantMap().value(QStringLiteral("durationText")).toString(), QString());

        TrackItem knownDur;
        knownDur.videoId = QStringLiteral("vid_known");
        knownDur.title = QStringLiteral("Known Length Track");
        knownDur.durationSeconds = 253;
        QCOMPARE(knownDur.toVariantMap().value(QStringLiteral("durationText")).toString(), QStringLiteral("4:13"));
    }

    void testLibraryArtistsCanonicalIdsAndContinuations()
    {
        const QByteArray artistsContRaw = R"json({
          "continuationContents": {
            "musicShelfContinuation": {
              "continuations": [{
                "nextContinuationData": { "continuation": "ART_CONT_2" }
              }],
              "contents": [
                {
                  "musicResponsiveListItemRenderer": {
                    "navigationEndpoint": {
                      "browseEndpoint": {
                        "browseId": "MPLAUC1234567890abcdef",
                        "browseEndpointContextSupportedConfigs": {
                          "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_LIBRARY_ARTIST" }
                        }
                      }
                    },
                    "flexColumns": [
                      { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Library Artist One" }] } } },
                      { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "12 songs" }] } } }
                    ]
                  }
                }
              ]
            }
          }
        })json";

        const BrowseDetailData cont1 = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(artistsContRaw).object(),
            QStringLiteral("FEmusic_library_corpus_track_artists"));
        QCOMPARE(cont1.continuation, QStringLiteral("ART_CONT_2"));
        QCOMPARE(cont1.shelves.size(), 1);
        QCOMPARE(cont1.shelves.first().items.size(), 1);
        QCOMPARE(cont1.shelves.first().items.first().kind, ShelfItem::Kind::Artist);
        QCOMPARE(cont1.shelves.first().items.first().browseId, QStringLiteral("UC1234567890abcdef"));
        QCOMPARE(cont1.shelves.first().items.first().title, QStringLiteral("Library Artist One"));

        const QByteArray artistsAppendRaw = R"json({
          "onResponseReceivedActions": [{
            "appendContinuationItemsAction": {
              "continuationItems": [
                {
                  "musicResponsiveListItemRenderer": {
                    "navigationEndpoint": {
                      "browseEndpoint": {
                        "browseId": "UCabcdef1234567890",
                        "browseEndpointContextSupportedConfigs": {
                          "browseEndpointContextMusicConfig": { "pageType": "MUSIC_PAGE_TYPE_ARTIST" }
                        }
                      }
                    },
                    "flexColumns": [
                      { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Subscribed Artist Two" }] } } },
                      { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "1.2M subscribers" }] } } }
                    ]
                  }
                },
                {
                  "continuationItemRenderer": {
                    "continuationEndpoint": {
                      "continuationCommand": { "token": "ART_CONT_3" }
                    }
                  }
                }
              ]
            }
          }]
        })json";

        const BrowseDetailData cont2 = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(artistsAppendRaw).object(),
            QStringLiteral("FEmusic_library_corpus_artists"));
        QCOMPARE(cont2.continuation, QStringLiteral("ART_CONT_3"));
        QCOMPARE(cont2.shelves.size(), 1);
        QCOMPARE(cont2.shelves.first().items.size(), 1);
        QCOMPARE(cont2.shelves.first().items.first().kind, ShelfItem::Kind::Artist);
        QCOMPARE(cont2.shelves.first().items.first().browseId, QStringLiteral("UCabcdef1234567890"));
    }

    void testVllmIgnoresSuggestionShelfAndHistoryPreservesTitledShelves()
    {
        const QByteArray vllmWithSugRaw = R"json({
          "contents": {
            "twoColumnBrowseResultsRenderer": {
              "secondaryContents": {
                "sectionListRenderer": {
                  "contents": [
                    {
                      "musicPlaylistShelfRenderer": {
                        "playlistId": "LM",
                        "contents": [
                          {
                            "musicResponsiveListItemRenderer": {
                              "playlistItemData": { "videoId": "real_liked_1" },
                              "flexColumns": [
                                { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Real Liked Track" }] } } },
                                { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Artist A" }] } } }
                              ]
                            }
                          }
                        ]
                      }
                    },
                    {
                      "musicShelfRenderer": {
                        "title": { "runs": [{ "text": "Suggestions" }] },
                        "continuations": [{
                          "nextContinuationData": { "continuation": "SUG_CONT_SHOULD_IGNORE" }
                        }],
                        "contents": [
                          {
                            "musicResponsiveListItemRenderer": {
                              "playlistItemData": { "videoId": "unliked_suggestion_amv" },
                              "flexColumns": [
                                { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Steins Gate Opening Full AMV" }] } } },
                                { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Random Uploader" }] } } }
                              ]
                            }
                          }
                        ]
                      }
                    }
                  ]
                }
              }
            }
          }
        })json";

        const BrowseDetailData vllm = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(vllmWithSugRaw).object(), QStringLiteral("VLLM"));
        QCOMPARE(vllm.tracks.size(), 1);
        QCOMPARE(vllm.tracks.first().videoId, QStringLiteral("real_liked_1"));
        QCOMPARE(vllm.continuation, QString());
        QVERIFY(vllm.shelves.isEmpty());

        const QByteArray historyRaw = R"json({
          "contents": {
            "singleColumnBrowseResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "selected": true,
                  "content": {
                    "sectionListRenderer": {
                      "contents": [{
                        "musicShelfRenderer": {
                          "title": { "runs": [{ "text": "Today" }] },
                          "contents": [{
                            "musicResponsiveListItemRenderer": {
                              "playlistItemData": { "videoId": "hist_track_1" },
                              "flexColumns": [
                                { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Played Today" }] } } },
                                { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Artist B" }] } } }
                              ]
                            }
                          }]
                        }
                      }]
                    }
                  }
                }
              }]
            }
          }
        })json";

        const BrowseDetailData history = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(historyRaw).object(), QStringLiteral("FEmusic_history"));
        QCOMPARE(history.tracks.size(), 1);
        QCOMPARE(history.tracks.first().videoId, QStringLiteral("hist_track_1"));
    }

    void testLikedVideosSkipsSuggestionShelves()
    {
        const QByteArray likedBrowseRaw = R"json({
          "contents": {
            "singleColumnBrowseResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "selected": true,
                  "content": {
                    "sectionListRenderer": {
                      "contents": [
                        {
                          "musicShelfRenderer": {
                            "contents": [{
                              "musicResponsiveListItemRenderer": {
                                "playlistItemData": { "videoId": "liked_primary_1" },
                                "flexColumns": [
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Primary Track" }] } } },
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Artist One" }] } } }
                                ]
                              }
                            }]
                          }
                        },
                        {
                          "musicShelfRenderer": {
                            "title": { "runs": [{ "text": "Suggestions" }] },
                            "continuations": [
                              { "nextContinuationData": { "continuation": "SUGGESTIONS_CONT" } }
                            ],
                            "contents": [{
                              "musicResponsiveListItemRenderer": {
                                "playlistItemData": { "videoId": "pop_suggestion_1" },
                                "flexColumns": [
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Random Pop Song" }] } } },
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Pop Star" }] } } }
                                ]
                              }
                            }]
                          }
                        },
                        {
                          "musicShelfRenderer": {
                            "title": { "runs": [{ "text": "Recommended for you" }] },
                            "contents": [{
                              "musicResponsiveListItemRenderer": {
                                "playlistItemData": { "videoId": "rec_suggestion_2" },
                                "flexColumns": [
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Another Suggested Song" }] } } },
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Other Artist" }] } } }
                                ]
                              }
                            }]
                          }
                        }
                      ]
                    }
                  }
                }
              }]
            }
          }
        })json";

        const BrowseDetailData likedBrowse = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(likedBrowseRaw).object(), QStringLiteral("FEmusic_liked_videos"));
        QCOMPARE(likedBrowse.tracks.size(), 1);
        QCOMPARE(likedBrowse.tracks.first().videoId, QStringLiteral("liked_primary_1"));
        QCOMPARE(likedBrowse.continuation, QString());
        QVERIFY(likedBrowse.shelves.isEmpty());

        const QByteArray likedContRaw = R"json({
          "continuationContents": {
            "musicShelfContinuation": {
              "continuations": [
                { "nextContinuationData": { "continuation": "BAD_SHELF_CONT" } }
              ],
              "contents": [{
                "musicResponsiveListItemRenderer": {
                  "playlistItemData": { "videoId": "bad_cont_suggestion" },
                  "flexColumns": [
                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Injected Song" }] } } },
                    { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Unknown" }] } } }
                  ]
                }
              }]
            }
          }
        })json";

        const BrowseDetailData likedCont = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(likedContRaw).object(), QStringLiteral("FEmusic_liked_videos"));
        QVERIFY(likedCont.tracks.isEmpty());
        QCOMPARE(likedCont.continuation, QString());

        const QByteArray playlistRaw = R"json({
          "contents": {
            "twoColumnBrowseResultsRenderer": {
              "secondaryContents": {
                "sectionListRenderer": {
                  "contents": [
                    {
                      "musicPlaylistShelfRenderer": {
                        "playlistId": "PL123",
                        "contents": [{
                          "musicResponsiveListItemRenderer": {
                            "playlistItemData": { "videoId": "pl_real_1" },
                            "flexColumns": [
                              { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Real Playlist Track" }] } } },
                              { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Playlist Artist" }] } } }
                            ]
                          }
                        }]
                      }
                    },
                    {
                      "musicShelfRenderer": {
                        "title": { "runs": [{ "text": "Suggestions" }] },
                        "continuations": [
                          { "nextContinuationData": { "continuation": "PL_SUG_CONT" } }
                        ],
                        "contents": [{
                          "musicResponsiveListItemRenderer": {
                            "playlistItemData": { "videoId": "pl_sug_1" },
                            "flexColumns": [
                              { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Suggested Track" }] } } },
                              { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Suggested Artist" }] } } }
                            ]
                          }
                        }]
                      }
                    }
                  ]
                }
              }
            }
          }
        })json";

        const BrowseDetailData plDetail = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(playlistRaw).object(), QStringLiteral("VLPL123"));
        QCOMPARE(plDetail.tracks.size(), 1);
        QCOMPARE(plDetail.tracks.first().videoId, QStringLiteral("pl_real_1"));
        QCOMPARE(plDetail.continuation, QString());
        QVERIFY(plDetail.shelves.isEmpty());
    }

    void testLikedSongsNeverDeduplicateVideoIds()
    {
        const QByteArray dupLikedRaw = R"json({
          "contents": {
            "singleColumnBrowseResultsRenderer": {
              "tabs": [{
                "tabRenderer": {
                  "selected": true,
                  "content": {
                    "sectionListRenderer": {
                      "contents": [{
                        "musicShelfRenderer": {
                          "contents": [
                            {
                              "musicResponsiveListItemRenderer": {
                                "playlistItemData": { "videoId": "vid_clean_orig" },
                                "flexColumns": [
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Track Name (Clean)" }] } } },
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Same Artist" }] } } }
                                ]
                              }
                            },
                            {
                              "musicResponsiveListItemRenderer": {
                                "playlistItemData": { "videoId": "vid_explicit_dup" },
                                "badges": [{ "musicInlineBadgeRenderer": { "icon": { "iconType": "MUSIC_EXPLICIT_BADGE" } } }],
                                "flexColumns": [
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Track Name" }] } } },
                                  { "musicResponsiveListItemFlexColumnRenderer": { "text": { "runs": [{ "text": "Same Artist" }] } } }
                                ]
                              }
                            }
                          ]
                        }
                      }]
                    }
                  }
                }
              }]
            }
          }
        })json";

        const BrowseDetailData libLiked = InnertubeParser::parseBrowseDetail(
            QJsonDocument::fromJson(dupLikedRaw).object(), QStringLiteral("FEmusic_liked_videos"));
        QCOMPARE(libLiked.tracks.size(), 2);
        QCOMPARE(libLiked.tracks.at(0).videoId, QStringLiteral("vid_clean_orig"));
        QCOMPARE(libLiked.tracks.at(1).videoId, QStringLiteral("vid_explicit_dup"));
    }
};

QTEST_MAIN(TestInnertubeParser)
#include "test_innertube_parser.moc"
