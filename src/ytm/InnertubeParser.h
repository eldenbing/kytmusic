#pragma once

#include "YtmTypes.h"

#include <QJsonObject>
#include <QList>
#include <QString>

namespace KytMusic {

class InnertubeParser
{
public:
    static HomePageData parseHome(const QJsonObject &root);
    static SearchResultsData parseSearch(const QJsonObject &root);
    static QList<TrackItem> parseSearchAllTracks(const QJsonObject &root);
    static QList<SearchSuggestion> parseSearchSuggestions(const QJsonObject &root);
    static BrowseDetailData parseBrowseDetail(const QJsonObject &root, const QString &browseId);
    static NextQueueData parseNext(const QJsonObject &root);
    static QList<TrackItem> parseQueueMetadata(const QJsonObject &root);
    static LyricsData parseLyrics(const QJsonObject &root);
    static CreditsData parseCredits(const QJsonObject &root);
    static CreditsData parseTopicDescriptionCredits(const QString &description,
                                                    const QString &title = QString(),
                                                    const QString &artist = QString(),
                                                    const QString &album = QString(),
                                                    const QString &uploader = QString(),
                                                    const QString &releaseDate = QString());

    static int parseDurationToSeconds(const QString &text);
    static QString extractRunText(const QJsonObject &runsOwner);
    static QString normalizeEditionTitle(const QString &title);
    static QString normalizeArtistName(const QString &name);
    static int explicitAudioScore(bool isExplicit, bool isVideo);
    static bool isVideoThumbnailUrl(const QString &url);
};

} // namespace KytMusic
