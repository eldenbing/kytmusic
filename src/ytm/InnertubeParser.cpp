#include "InnertubeParser.h"

#include "LyricsParser.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QUrl>

#include <algorithm>

namespace KytMusic {

namespace {

QString normalizeThumbUrl(const QString &url)
{
    if (url.startsWith(QStringLiteral("//"))) {
        return QStringLiteral("https:") + url;
    }
    return url;
}

bool isSuggestionShelfTitle(const QString &title)
{
    const QString low = title.trimmed().toLower();
    if (low.isEmpty()) {
        return false;
    }
    return low.contains(QStringLiteral("suggestion"))
           || low.contains(QStringLiteral("recommended"))
           || low.contains(QStringLiteral("related"))
           || low.contains(QStringLiteral("you might also like"))
           || low.contains(QStringLiteral("more like this"))
           || low.contains(QStringLiteral("similar"));
}

QString pickBestThumbFromArray(const QJsonArray &arr)
{
    if (arr.isEmpty()) {
        return QString();
    }
    QString bestUrl;
    qint64 bestScore = -1;
    for (int i = 0; i < arr.size(); ++i) {
        const QJsonObject obj = arr.at(i).toObject();
        const QString url = normalizeThumbUrl(obj.value(QStringLiteral("url")).toString());
        if (url.isEmpty()) {
            continue;
        }
        const int w = obj.value(QStringLiteral("width")).toInt();
        const int h = obj.value(QStringLiteral("height")).toInt();
        const bool isVid = InnertubeParser::isVideoThumbnailUrl(url);
        const int maxDim = qMax(w, h);
        const bool isSquare = !isVid && (w <= 0 || h <= 0 || qAbs(w - h) <= qMax(4, maxDim / 10));
        const int tier = isSquare ? 3 : (!isVid ? 2 : 1);
        const qint64 score = qint64(tier) * 1000000LL + qint64(qMin(99999, maxDim)) * 100LL + i;
        if (score > bestScore) {
            bestScore = score;
            bestUrl = url;
        }
    }
    return bestUrl;
}

QString bestThumbnailUrl(const QJsonObject &parent)
{
    const QJsonArray thumbs = parent.value(QStringLiteral("thumbnail"))
                                  .toObject()
                                  .value(QStringLiteral("thumbnails"))
                                  .toArray();
    if (!thumbs.isEmpty()) {
        return pickBestThumbFromArray(thumbs);
    }
    const QJsonArray direct = parent.value(QStringLiteral("thumbnails")).toArray();
    if (!direct.isEmpty()) {
        return pickBestThumbFromArray(direct);
    }
    const QJsonObject rendererThumbs = parent.value(QStringLiteral("musicThumbnailRenderer"))
                                           .toObject()
                                           .value(QStringLiteral("thumbnail"))
                                           .toObject();
    const QJsonArray arr = rendererThumbs.value(QStringLiteral("thumbnails")).toArray();
    if (!arr.isEmpty()) {
        return pickBestThumbFromArray(arr);
    }
    return QString();
}

QString extractContinuationFromArray(const QJsonArray &continuations)
{
    for (const auto &val : continuations) {
        const QJsonObject obj = val.toObject();
        if (obj.contains(QStringLiteral("nextContinuationData"))) {
            return obj.value(QStringLiteral("nextContinuationData"))
                .toObject()
                .value(QStringLiteral("continuation"))
                .toString();
        }
        if (obj.contains(QStringLiteral("nextRadioContinuationData"))) {
            return obj.value(QStringLiteral("nextRadioContinuationData"))
                .toObject()
                .value(QStringLiteral("continuation"))
                .toString();
        }
    }
    return QString();
}

bool hasExplicitBadge(const QJsonArray &badges)
{
    for (const auto &val : badges) {
        const QString iconType = val.toObject()
                                     .value(QStringLiteral("musicInlineBadgeRenderer"))
                                     .toObject()
                                     .value(QStringLiteral("icon"))
                                     .toObject()
                                     .value(QStringLiteral("iconType"))
                                     .toString();
        if (iconType == QStringLiteral("MUSIC_EXPLICIT_BADGE")) {
            return true;
        }
    }
    return false;
}

QString extractLikeStatus(const QJsonObject &menuParent)
{
    const QJsonObject menuRenderer = menuParent.value(QStringLiteral("menu"))
                                         .toObject()
                                         .value(QStringLiteral("menuRenderer"))
                                         .toObject();
    if (menuRenderer.isEmpty()) {
        return QStringLiteral("INDIFFERENT");
    }

    // 1. Authoritative topLevelButtons likeButtonRenderer anywhere in the array
    const QJsonArray topButtons = menuRenderer.value(QStringLiteral("topLevelButtons")).toArray();
    for (const auto &btnVal : topButtons) {
        const QJsonObject likeBtn = btnVal.toObject().value(QStringLiteral("likeButtonRenderer")).toObject();
        if (!likeBtn.isEmpty()) {
            const QString status = likeBtn.value(QStringLiteral("likeStatus")).toString().trimmed().toUpper();
            if (status == QStringLiteral("LIKE") || status == QStringLiteral("DISLIKE")
                || status == QStringLiteral("INDIFFERENT")) {
                return status;
            }
            return QStringLiteral("INDIFFERENT");
        }
    }

    // 2. Toggle menu items (check explicit likeEndpoint action semantics first)
    const QJsonArray items = menuRenderer.value(QStringLiteral("items")).toArray();
    for (const auto &item : items) {
        const QJsonObject toggle = item.toObject().value(QStringLiteral("toggleMenuServiceItemRenderer")).toObject();
        if (toggle.isEmpty()) {
            continue;
        }
        const QString defaultStatus = toggle.value(QStringLiteral("defaultServiceEndpoint"))
                                          .toObject()
                                          .value(QStringLiteral("likeEndpoint"))
                                          .toObject()
                                          .value(QStringLiteral("status"))
                                          .toString()
                                          .trimmed()
                                          .toUpper();
        const QString toggledStatus = toggle.value(QStringLiteral("toggledServiceEndpoint"))
                                          .toObject()
                                          .value(QStringLiteral("likeEndpoint"))
                                          .toObject()
                                          .value(QStringLiteral("status"))
                                          .toString()
                                          .trimmed()
                                          .toUpper();
        const bool isToggled = toggle.value(QStringLiteral("isToggled")).toBool();

        if (!defaultStatus.isEmpty() || !toggledStatus.isEmpty()) {
            // The current state is the state that requires toggling away from it:
            // next click invokes toggledServiceEndpoint if isToggled, else defaultServiceEndpoint.
            const QString nextAction = isToggled ? toggledStatus : defaultStatus;
            const QString inactiveAction = isToggled ? defaultStatus : toggledStatus;
            if (nextAction == QStringLiteral("INDIFFERENT")) {
                if (inactiveAction == QStringLiteral("LIKE")) {
                    return QStringLiteral("LIKE");
                }
                if (inactiveAction == QStringLiteral("DISLIKE")) {
                    return QStringLiteral("DISLIKE");
                }
            }
            if (nextAction == QStringLiteral("LIKE") || nextAction == QStringLiteral("DISLIKE")) {
                // Next click will set LIKE or DISLIKE, meaning the item is not currently in that state
                if (inactiveAction == QStringLiteral("INDIFFERENT")) {
                    return QStringLiteral("INDIFFERENT");
                }
            }
            continue;
        }

        // Fallback icon-only check when endpoints are absent (only safe for outline->filled toggle)
        const QString defaultIcon = toggle.value(QStringLiteral("defaultIcon"))
                                        .toObject()
                                        .value(QStringLiteral("iconType"))
                                        .toString();
        if (defaultIcon == QStringLiteral("THUMB_UP_OUTLINE") && isToggled) {
            return QStringLiteral("LIKE");
        }
    }

    return QStringLiteral("INDIFFERENT");
}

QString extractPlaylistIdFromMenu(const QJsonObject &obj)
{
    const QJsonArray items = obj.value(QStringLiteral("menu"))
                                 .toObject()
                                 .value(QStringLiteral("menuRenderer"))
                                 .toObject()
                                 .value(QStringLiteral("items"))
                                 .toArray();
    for (const auto &itemVal : items) {
        const QJsonObject item = itemVal.toObject();
        const QJsonObject nav = item.value(QStringLiteral("menuNavigationItemRenderer"))
                                    .toObject()
                                    .value(QStringLiteral("navigationEndpoint"))
                                    .toObject();
        if (nav.contains(QStringLiteral("watchPlaylistEndpoint"))) {
            return nav.value(QStringLiteral("watchPlaylistEndpoint"))
                .toObject()
                .value(QStringLiteral("playlistId"))
                .toString();
        }
        if (nav.contains(QStringLiteral("watchEndpoint"))) {
            const QString pl = nav.value(QStringLiteral("watchEndpoint"))
                                   .toObject()
                                   .value(QStringLiteral("playlistId"))
                                   .toString();
            if (!pl.isEmpty()) {
                return pl;
            }
        }
    }
    return QString();
}

void parseRunsMetadata(const QJsonArray &runs,
                       QList<ArtistRef> &artists,
                       AlbumRef &album,
                       int &durationSeconds,
                       QString &durationText,
                       QStringList &plainParts)
{
    for (const auto &runVal : runs) {
        const QJsonObject run = runVal.toObject();
        const QString text = run.value(QStringLiteral("text")).toString();
        if (text.isEmpty() || text == QStringLiteral(" • ") || text == QStringLiteral("•") || text == QStringLiteral(" & ")) {
            continue;
        }
        const QJsonObject browseEp = run.value(QStringLiteral("navigationEndpoint"))
                                         .toObject()
                                         .value(QStringLiteral("browseEndpoint"))
                                         .toObject();
        const QString browseId = browseEp.value(QStringLiteral("browseId")).toString();
        const QString pageType = browseEp.value(QStringLiteral("browseEndpointContextSupportedConfigs"))
                                     .toObject()
                                     .value(QStringLiteral("browseEndpointContextMusicConfig"))
                                     .toObject()
                                     .value(QStringLiteral("pageType"))
                                     .toString();

        if (pageType == QStringLiteral("MUSIC_PAGE_TYPE_ARTIST") || browseId.startsWith(QStringLiteral("UC"))) {
            artists.append(ArtistRef{text, browseId});
        } else if (pageType == QStringLiteral("MUSIC_PAGE_TYPE_ALBUM") || browseId.startsWith(QStringLiteral("MPREb_"))) {
            if (album.title.isEmpty()) {
                album = AlbumRef{text, browseId};
            }
        } else {
            const int parsedDur = InnertubeParser::parseDurationToSeconds(text);
            if (parsedDur > 0 && durationSeconds == 0) {
                durationSeconds = parsedDur;
                durationText = text;
            } else {
                plainParts.append(text);
            }
        }
    }
}

ShelfItem::Kind kindFromPageType(const QString &pageType, const QString &browseId)
{
    if (pageType == QStringLiteral("MUSIC_PAGE_TYPE_ALBUM") || browseId.startsWith(QStringLiteral("MPREb_"))) {
        return ShelfItem::Kind::Album;
    }
    if (pageType == QStringLiteral("MUSIC_PAGE_TYPE_PLAYLIST") || browseId.startsWith(QStringLiteral("VL"))
        || browseId.startsWith(QStringLiteral("PL"))) {
        return ShelfItem::Kind::Playlist;
    }
    if (pageType == QStringLiteral("MUSIC_PAGE_TYPE_ARTIST")
        || pageType == QStringLiteral("MUSIC_PAGE_TYPE_LIBRARY_ARTIST")
        || browseId.startsWith(QStringLiteral("UC"))
        || browseId.startsWith(QStringLiteral("MPLAUC"))) {
        return ShelfItem::Kind::Artist;
    }
    if (pageType == QStringLiteral("MUSIC_PAGE_TYPE_NON_MUSIC_AUDIO_TRACK_PAGE")) {
        return ShelfItem::Kind::Track;
    }
    return ShelfItem::Kind::Unknown;
}

QString canonicalArtistBrowseId(const QString &browseId)
{
    if (browseId.startsWith(QStringLiteral("MPLAUC"))) {
        return browseId.mid(4);
    }
    return browseId;
}

QString primaryArtistKeyForTrack(const TrackItem &t)
{
    if (t.artists.isEmpty()) {
        return QString();
    }
    return InnertubeParser::normalizeArtistName(t.artists.first().name);
}

QString primaryArtistKeyForShelfItem(const ShelfItem &item)
{
    if (!item.artists.isEmpty()) {
        return InnertubeParser::normalizeArtistName(item.artists.first().name);
    }
    if (item.subtitle.isEmpty()) {
        return QString();
    }
    static const QRegularExpression splitRe(QStringLiteral(R"(\s*[•·]\s*)"));
    static const QRegularExpression yearRe(QStringLiteral(R"(^\d{4}$)"));
    static const QRegularExpression durRe(QStringLiteral(R"(^(?:\d+:)?\d{1,2}:\d{2}$)"));
    static const QRegularExpression countRe(
        QStringLiteral(R"(\d.*(?:play|view|subscriber|song|track))"),
        QRegularExpression::CaseInsensitiveOption);

    const QStringList parts = item.subtitle.split(splitRe, Qt::SkipEmptyParts);
    for (const QString &rawPart : parts) {
        const QString part = rawPart.trimmed();
        const QString lower = part.toLower();
        if (part.isEmpty() || lower == QStringLiteral("album") || lower == QStringLiteral("single")
            || lower == QStringLiteral("ep") || lower == QStringLiteral("song")
            || lower == QStringLiteral("video") || lower == QStringLiteral("playlist")
            || lower == QStringLiteral("artist") || lower == QStringLiteral("profile")
            || lower == QStringLiteral("podcast") || lower == QStringLiteral("episode")
            || lower == QStringLiteral("explicit")) {
            continue;
        }
        if (yearRe.match(part).hasMatch() || durRe.match(part).hasMatch() || countRe.match(part).hasMatch()) {
            continue;
        }
        const QString key = InnertubeParser::normalizeArtistName(part);
        if (!key.isEmpty()) {
            return key;
        }
    }
    return QString();
}

struct DedupGroupInfo {
    int firstGroupIndex = -1;
    int bestIndex = -1;
    int bestScore = -1;
    int minScore = 999;
    bool hasExplicit = false;
    int count = 0;
};

void deduplicateTracksPreferExplicit(QList<TrackItem> &tracks)
{
    if (tracks.size() < 2) {
        return;
    }

    QList<QString> keys;
    keys.reserve(tracks.size());
    QHash<QString, DedupGroupInfo> groups;

    for (int i = 0; i < tracks.size(); ++i) {
        const TrackItem &t = tracks.at(i);
        const QString titleKey = InnertubeParser::normalizeEditionTitle(t.title);
        if (titleKey.isEmpty()) {
            keys.append(QString());
            continue;
        }
        const QString artistKey = primaryArtistKeyForTrack(t);
        const QString key = titleKey + QChar(0x1f) + artistKey;
        keys.append(key);

        const int score = InnertubeParser::explicitAudioScore(t.isExplicit, t.isVideo);
        auto &info = groups[key];
        if (info.firstGroupIndex < 0) {
            info.firstGroupIndex = i;
        }
        ++info.count;
        info.minScore = qMin(info.minScore, score);
        if (t.isExplicit) {
            info.hasExplicit = true;
        }
        if (score > info.bestScore) {
            info.bestScore = score;
            info.bestIndex = i;
        }
    }

    QList<TrackItem> out;
    out.reserve(tracks.size());
    for (int i = 0; i < tracks.size(); ++i) {
        const QString &key = keys.at(i);
        if (key.isEmpty()) {
            out.append(tracks.at(i));
            continue;
        }
        const DedupGroupInfo &info = groups.value(key);
        const bool shouldCollapse = (info.count > 1) && (info.bestScore > info.minScore || info.hasExplicit);
        if (!shouldCollapse) {
            out.append(tracks.at(i));
        } else if (i == info.firstGroupIndex) {
            out.append(tracks.at(info.bestIndex));
        }
    }
    tracks = std::move(out);
}

void deduplicateShelfItemsPreferExplicit(QList<ShelfItem> &items)
{
    if (items.size() < 2) {
        return;
    }

    QList<QString> keys;
    keys.reserve(items.size());
    QHash<QString, DedupGroupInfo> groups;

    for (int i = 0; i < items.size(); ++i) {
        const ShelfItem &item = items.at(i);
        if (item.kind == ShelfItem::Kind::Artist || item.kind == ShelfItem::Kind::Mood) {
            keys.append(QString());
            continue;
        }
        const QString titleKey = InnertubeParser::normalizeEditionTitle(item.title);
        if (titleKey.isEmpty()) {
            keys.append(QString());
            continue;
        }
        const QString artistKey = primaryArtistKeyForShelfItem(item);
        const QString key = QString::number(static_cast<int>(item.kind)) + QChar(0x1f) + titleKey
                            + QChar(0x1f) + artistKey;
        keys.append(key);

        const int score = InnertubeParser::explicitAudioScore(item.isExplicit, item.isVideo);
        auto &info = groups[key];
        if (info.firstGroupIndex < 0) {
            info.firstGroupIndex = i;
        }
        ++info.count;
        info.minScore = qMin(info.minScore, score);
        if (item.isExplicit) {
            info.hasExplicit = true;
        }
        if (score > info.bestScore) {
            info.bestScore = score;
            info.bestIndex = i;
        }
    }

    QList<ShelfItem> out;
    out.reserve(items.size());
    for (int i = 0; i < items.size(); ++i) {
        const QString &key = keys.at(i);
        if (key.isEmpty()) {
            out.append(items.at(i));
            continue;
        }
        const DedupGroupInfo &info = groups.value(key);
        const bool shouldCollapse = (info.count > 1) && (info.bestScore > info.minScore || info.hasExplicit);
        if (!shouldCollapse) {
            out.append(items.at(i));
        } else if (i == info.firstGroupIndex) {
            out.append(items.at(info.bestIndex));
        }
    }
    items = std::move(out);
}

ShelfItem parseResponsiveListItem(const QJsonObject &renderer)
{
    ShelfItem item;
    item.thumbnailUrl = bestThumbnailUrl(renderer.value(QStringLiteral("thumbnail")).toObject());
    item.isExplicit = hasExplicitBadge(renderer.value(QStringLiteral("badges")).toArray());
    item.likeStatus = extractLikeStatus(renderer);
    item.playlistId = extractPlaylistIdFromMenu(renderer);

    // Direct navigation on item (albums, artists, playlists)
    const QJsonObject navEndpoint = renderer.value(QStringLiteral("navigationEndpoint")).toObject();
    if (navEndpoint.contains(QStringLiteral("browseEndpoint"))) {
        const QJsonObject browseEp = navEndpoint.value(QStringLiteral("browseEndpoint")).toObject();
        item.browseId = browseEp.value(QStringLiteral("browseId")).toString();
        item.params = browseEp.value(QStringLiteral("params")).toString();
        const QString pageType = browseEp.value(QStringLiteral("browseEndpointContextSupportedConfigs"))
                                     .toObject()
                                     .value(QStringLiteral("browseEndpointContextMusicConfig"))
                                     .toObject()
                                     .value(QStringLiteral("pageType"))
                                     .toString();
        item.kind = kindFromPageType(pageType, item.browseId);
    }

    // Playable videoId
    const QJsonObject playNav = renderer.value(QStringLiteral("overlay"))
                                    .toObject()
                                    .value(QStringLiteral("musicItemThumbnailOverlayRenderer"))
                                    .toObject()
                                    .value(QStringLiteral("content"))
                                    .toObject()
                                    .value(QStringLiteral("musicPlayButtonRenderer"))
                                    .toObject()
                                    .value(QStringLiteral("playNavigationEndpoint"))
                                    .toObject();
    if (playNav.contains(QStringLiteral("watchEndpoint"))) {
        const QJsonObject watchEp = playNav.value(QStringLiteral("watchEndpoint")).toObject();
        item.videoId = watchEp.value(QStringLiteral("videoId")).toString();
        if (item.playlistId.isEmpty()) {
            item.playlistId = watchEp.value(QStringLiteral("playlistId")).toString();
        }
        const QString musicVideoType = watchEp.value(QStringLiteral("watchEndpointMusicSupportedConfigs"))
                                           .toObject()
                                           .value(QStringLiteral("watchEndpointMusicConfig"))
                                           .toObject()
                                           .value(QStringLiteral("musicVideoType"))
                                           .toString();
        item.isVideo = (musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_OMV")
                        || musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_UGC"));
    }

    const QJsonObject playlistData = renderer.value(QStringLiteral("playlistItemData")).toObject();
    if (item.videoId.isEmpty()) {
        item.videoId = playlistData.value(QStringLiteral("videoId")).toString();
    }

    const QJsonArray flexCols = renderer.value(QStringLiteral("flexColumns")).toArray();
    if (!flexCols.isEmpty()) {
        const QJsonObject col0Text = flexCols.at(0)
                                         .toObject()
                                         .value(QStringLiteral("musicResponsiveListItemFlexColumnRenderer"))
                                         .toObject()
                                         .value(QStringLiteral("text"))
                                         .toObject();
        item.title = InnertubeParser::extractRunText(col0Text);
        const QJsonArray col0Runs = col0Text.value(QStringLiteral("runs")).toArray();
        if (!col0Runs.isEmpty()) {
            const QJsonObject runNav = col0Runs.first().toObject().value(QStringLiteral("navigationEndpoint")).toObject();
            if (item.browseId.isEmpty() && runNav.contains(QStringLiteral("browseEndpoint"))) {
                const QJsonObject browseEp = runNav.value(QStringLiteral("browseEndpoint")).toObject();
                item.browseId = browseEp.value(QStringLiteral("browseId")).toString();
                if (item.params.isEmpty()) {
                    item.params = browseEp.value(QStringLiteral("params")).toString();
                }
                if (item.kind == ShelfItem::Kind::Unknown) {
                    const QString pageType = browseEp.value(QStringLiteral("browseEndpointContextSupportedConfigs"))
                                                 .toObject()
                                                 .value(QStringLiteral("browseEndpointContextMusicConfig"))
                                                 .toObject()
                                                 .value(QStringLiteral("pageType"))
                                                 .toString();
                    item.kind = kindFromPageType(pageType, item.browseId);
                }
            }
            if (item.videoId.isEmpty() && runNav.contains(QStringLiteral("watchEndpoint"))) {
                const QJsonObject runWatch = runNav.value(QStringLiteral("watchEndpoint")).toObject();
                item.videoId = runWatch.value(QStringLiteral("videoId")).toString();
                if (item.playlistId.isEmpty()) {
                    item.playlistId = runWatch.value(QStringLiteral("playlistId")).toString();
                }
                const QString musicVideoType = runWatch.value(QStringLiteral("watchEndpointMusicSupportedConfigs"))
                                                   .toObject()
                                                   .value(QStringLiteral("watchEndpointMusicConfig"))
                                                   .toObject()
                                                   .value(QStringLiteral("musicVideoType"))
                                                   .toString();
                item.isVideo = (musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_OMV")
                                || musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_UGC"));
            }
        }
    }

    QStringList plainParts;
    for (int i = 1; i < flexCols.size(); ++i) {
        const QJsonObject colText = flexCols.at(i)
                                        .toObject()
                                        .value(QStringLiteral("musicResponsiveListItemFlexColumnRenderer"))
                                        .toObject()
                                        .value(QStringLiteral("text"))
                                        .toObject();
        parseRunsMetadata(colText.value(QStringLiteral("runs")).toArray(),
                          item.artists, item.album, item.durationSeconds, item.durationText, plainParts);
    }

    const QJsonArray fixedCols = renderer.value(QStringLiteral("fixedColumns")).toArray();
    for (const auto &fixedVal : fixedCols) {
        const QJsonObject textObj = fixedVal.toObject()
                                        .value(QStringLiteral("musicResponsiveListItemFixedColumnRenderer"))
                                        .toObject()
                                        .value(QStringLiteral("text"))
                                        .toObject();
        const QString text = InnertubeParser::extractRunText(textObj);
        const int parsedDur = InnertubeParser::parseDurationToSeconds(text);
        if (parsedDur > 0 && item.durationSeconds == 0) {
            item.durationSeconds = parsedDur;
            item.durationText = text;
        }
    }

    if (item.kind == ShelfItem::Kind::Unknown && !item.videoId.isEmpty()) {
        item.kind = ShelfItem::Kind::Track;
    }
    if (item.kind == ShelfItem::Kind::Artist) {
        item.browseId = canonicalArtistBrowseId(item.browseId);
    }

    if (item.subtitle.isEmpty()) {
        QStringList sub;
        if (!item.artists.isEmpty()) {
            QStringList names;
            for (const auto &a : item.artists) {
                names.append(a.name);
            }
            sub.append(names.join(QStringLiteral(", ")));
        }
        if (!item.album.title.isEmpty()) {
            sub.append(item.album.title);
        }
        for (const QString &p : plainParts) {
            if (!sub.contains(p)) {
                sub.append(p);
            }
        }
        item.subtitle = sub.join(QStringLiteral(" • "));
    }

    return item;
}

TrackItem trackFromResponsiveListItem(const QJsonObject &renderer,
                                      const AlbumRef &fallbackAlbum = {},
                                      const QList<ArtistRef> &fallbackArtists = {})
{
    ShelfItem s = parseResponsiveListItem(renderer);
    TrackItem t = s.toTrackItem();
    t.setVideoId = renderer.value(QStringLiteral("playlistItemData")).toObject().value(QStringLiteral("playlistSetVideoId")).toString();
    if (t.album.title.isEmpty() && !fallbackAlbum.title.isEmpty()) {
        t.album = fallbackAlbum;
    }
    if (t.artists.isEmpty() && !fallbackArtists.isEmpty()) {
        t.artists = fallbackArtists;
    }
    return t;
}

ShelfItem parseTwoRowItem(const QJsonObject &renderer)
{
    ShelfItem item;
    item.title = InnertubeParser::extractRunText(renderer.value(QStringLiteral("title")).toObject());
    item.thumbnailUrl = bestThumbnailUrl(renderer.value(QStringLiteral("thumbnailRenderer")).toObject());
    item.isExplicit = hasExplicitBadge(renderer.value(QStringLiteral("subtitleBadges")).toArray());
    item.likeStatus = extractLikeStatus(renderer);
    item.playlistId = extractPlaylistIdFromMenu(renderer);

    const QJsonObject nav = renderer.value(QStringLiteral("navigationEndpoint")).toObject();
    if (nav.contains(QStringLiteral("watchEndpoint"))) {
        const QJsonObject watchEp = nav.value(QStringLiteral("watchEndpoint")).toObject();
        item.videoId = watchEp.value(QStringLiteral("videoId")).toString();
        if (item.playlistId.isEmpty()) {
            item.playlistId = watchEp.value(QStringLiteral("playlistId")).toString();
        }
        item.kind = ShelfItem::Kind::Track;
        const QString musicVideoType = watchEp.value(QStringLiteral("watchEndpointMusicSupportedConfigs"))
                                           .toObject()
                                           .value(QStringLiteral("watchEndpointMusicConfig"))
                                           .toObject()
                                           .value(QStringLiteral("musicVideoType"))
                                           .toString();
        item.isVideo = (musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_OMV")
                        || musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_UGC"));
    } else if (nav.contains(QStringLiteral("browseEndpoint"))) {
        const QJsonObject browseEp = nav.value(QStringLiteral("browseEndpoint")).toObject();
        item.browseId = browseEp.value(QStringLiteral("browseId")).toString();
        item.params = browseEp.value(QStringLiteral("params")).toString();
        const QString pageType = browseEp.value(QStringLiteral("browseEndpointContextSupportedConfigs"))
                                     .toObject()
                                     .value(QStringLiteral("browseEndpointContextMusicConfig"))
                                     .toObject()
                                     .value(QStringLiteral("pageType"))
                                     .toString();
        item.kind = kindFromPageType(pageType, item.browseId);
    }

    const QJsonObject subtitleObj = renderer.value(QStringLiteral("subtitle")).toObject();
    QStringList plainParts;
    parseRunsMetadata(subtitleObj.value(QStringLiteral("runs")).toArray(),
                      item.artists, item.album, item.durationSeconds, item.durationText, plainParts);
    item.subtitle = InnertubeParser::extractRunText(subtitleObj);
    if (item.kind == ShelfItem::Kind::Artist) {
        item.browseId = canonicalArtistBrowseId(item.browseId);
    }
    return item;
}

ShelfItem parseNavigationButton(const QJsonObject &renderer)
{
    ShelfItem item;
    item.kind = ShelfItem::Kind::Mood;
    item.title = InnertubeParser::extractRunText(renderer.value(QStringLiteral("buttonText")).toObject());
    const QJsonObject browseEp = renderer.value(QStringLiteral("clickCommand"))
                                     .toObject()
                                     .value(QStringLiteral("browseEndpoint"))
                                     .toObject();
    item.browseId = browseEp.value(QStringLiteral("browseId")).toString();
    item.params = browseEp.value(QStringLiteral("params")).toString();
    return item;
}

HomeShelf parseCarouselShelf(const QJsonObject &shelfObj)
{
    HomeShelf shelf;
    const QJsonObject header = shelfObj.value(QStringLiteral("header"))
                                   .toObject()
                                   .value(QStringLiteral("musicCarouselShelfBasicHeaderRenderer"))
                                   .toObject();
    shelf.title = InnertubeParser::extractRunText(header.value(QStringLiteral("title")).toObject());
    shelf.strapline = InnertubeParser::extractRunText(header.value(QStringLiteral("strapline")).toObject());

    const QJsonObject moreBrowse = header.value(QStringLiteral("moreContentButton"))
                                       .toObject()
                                       .value(QStringLiteral("buttonRenderer"))
                                       .toObject()
                                       .value(QStringLiteral("navigationEndpoint"))
                                       .toObject()
                                       .value(QStringLiteral("browseEndpoint"))
                                       .toObject();
    shelf.browseId = moreBrowse.value(QStringLiteral("browseId")).toString();
    shelf.params = moreBrowse.value(QStringLiteral("params")).toString();

    const QJsonArray contents = shelfObj.value(QStringLiteral("contents")).toArray();
    for (const auto &cVal : contents) {
        const QJsonObject cObj = cVal.toObject();
        if (cObj.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
            shelf.items.append(parseResponsiveListItem(cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject()));
        } else if (cObj.contains(QStringLiteral("musicTwoRowItemRenderer"))) {
            shelf.items.append(parseTwoRowItem(cObj.value(QStringLiteral("musicTwoRowItemRenderer")).toObject()));
        } else if (cObj.contains(QStringLiteral("musicNavigationButtonRenderer"))) {
            shelf.items.append(parseNavigationButton(cObj.value(QStringLiteral("musicNavigationButtonRenderer")).toObject()));
        }
    }
    deduplicateShelfItemsPreferExplicit(shelf.items);
    int trackCount = 0;
    for (const auto &item : shelf.items) {
        if (item.kind == ShelfItem::Kind::Track) {
            ++trackCount;
        }
    }
    shelf.isTrackShelf = (!shelf.items.isEmpty() && trackCount == shelf.items.size());
    return shelf;
}

HomeShelf parseMusicShelf(const QJsonObject &shelfObj)
{
    HomeShelf shelf;
    shelf.title = InnertubeParser::extractRunText(shelfObj.value(QStringLiteral("title")).toObject());
    const QJsonObject bottomEp = shelfObj.value(QStringLiteral("bottomEndpoint"))
                                     .toObject()
                                     .value(QStringLiteral("browseEndpoint"))
                                     .toObject();
    shelf.browseId = bottomEp.value(QStringLiteral("browseId")).toString();
    shelf.params = bottomEp.value(QStringLiteral("params")).toString();

    const QJsonArray contents = shelfObj.value(QStringLiteral("contents")).toArray();
    for (const auto &cVal : contents) {
        const QJsonObject cObj = cVal.toObject();
        if (cObj.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
            shelf.items.append(parseResponsiveListItem(cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject()));
        }
    }
    deduplicateShelfItemsPreferExplicit(shelf.items);
    int trackCount = 0;
    for (const auto &item : shelf.items) {
        if (item.kind == ShelfItem::Kind::Track) {
            ++trackCount;
        }
    }
    shelf.isTrackShelf = (!shelf.items.isEmpty() && trackCount == shelf.items.size());
    return shelf;
}

QList<MoodChip> parseChips(const QJsonObject &sectionList)
{
    QList<MoodChip> chips;
    const QJsonArray chipArr = sectionList.value(QStringLiteral("header"))
                                   .toObject()
                                   .value(QStringLiteral("chipCloudRenderer"))
                                   .toObject()
                                   .value(QStringLiteral("chips"))
                                   .toArray();
    for (const auto &val : chipArr) {
        const QJsonObject chipObj = val.toObject().value(QStringLiteral("chipCloudChipRenderer")).toObject();
        MoodChip chip;
        chip.title = InnertubeParser::extractRunText(chipObj.value(QStringLiteral("text")).toObject());
        chip.params = chipObj.value(QStringLiteral("navigationEndpoint"))
                          .toObject()
                          .value(QStringLiteral("browseEndpoint"))
                          .toObject()
                          .value(QStringLiteral("params"))
                          .toString();
        chip.isSelected = chipObj.value(QStringLiteral("isSelected")).toBool();
        if (!chip.title.isEmpty()) {
            chips.append(std::move(chip));
        }
    }
    return chips;
}

QJsonObject findSectionListRenderer(const QJsonObject &root)
{
    if (root.contains(QStringLiteral("continuationContents"))) {
        return root.value(QStringLiteral("continuationContents"))
            .toObject()
            .value(QStringLiteral("sectionListContinuation"))
            .toObject();
    }

    const QJsonObject singleCol = root.value(QStringLiteral("contents"))
                                      .toObject()
                                      .value(QStringLiteral("singleColumnBrowseResultsRenderer"))
                                      .toObject();
    if (!singleCol.isEmpty()) {
        const QJsonArray tabs = singleCol.value(QStringLiteral("tabs")).toArray();
        for (const auto &tabVal : tabs) {
            const QJsonObject tab = tabVal.toObject().value(QStringLiteral("tabRenderer")).toObject();
            if (tab.value(QStringLiteral("selected")).toBool(true)) {
                return tab.value(QStringLiteral("content"))
                    .toObject()
                    .value(QStringLiteral("sectionListRenderer"))
                    .toObject();
            }
        }
    }

    const QJsonObject twoCol = root.value(QStringLiteral("contents"))
                                   .toObject()
                                   .value(QStringLiteral("twoColumnBrowseResultsRenderer"))
                                   .toObject();
    if (!twoCol.isEmpty()) {
        return twoCol.value(QStringLiteral("secondaryContents"))
            .toObject()
            .value(QStringLiteral("sectionListRenderer"))
            .toObject();
    }

    return QJsonObject();
}

TrackItem parsePlaylistPanelVideo(const QJsonObject &renderer)
{
    TrackItem track;
    track.videoId = renderer.value(QStringLiteral("videoId")).toString();
    track.title = InnertubeParser::extractRunText(renderer.value(QStringLiteral("title")).toObject());
    track.thumbnailUrl = bestThumbnailUrl(renderer);
    track.isExplicit = hasExplicitBadge(renderer.value(QStringLiteral("badges")).toArray());
    track.likeStatus = extractLikeStatus(renderer);
    track.playlistId = renderer.value(QStringLiteral("navigationEndpoint"))
                           .toObject()
                           .value(QStringLiteral("watchEndpoint"))
                           .toObject()
                           .value(QStringLiteral("playlistId"))
                           .toString();

    const QString musicVideoType = renderer.value(QStringLiteral("navigationEndpoint"))
                                       .toObject()
                                       .value(QStringLiteral("watchEndpoint"))
                                       .toObject()
                                       .value(QStringLiteral("watchEndpointMusicSupportedConfigs"))
                                       .toObject()
                                       .value(QStringLiteral("watchEndpointMusicConfig"))
                                       .toObject()
                                       .value(QStringLiteral("musicVideoType"))
                                       .toString();
    track.isVideo = (musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_OMV")
                     || musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_UGC"));

    track.durationText = InnertubeParser::extractRunText(renderer.value(QStringLiteral("lengthText")).toObject());
    track.durationSeconds = InnertubeParser::parseDurationToSeconds(track.durationText);

    QStringList plainParts;
    parseRunsMetadata(renderer.value(QStringLiteral("longBylineText")).toObject().value(QStringLiteral("runs")).toArray(),
                      track.artists, track.album, track.durationSeconds, track.durationText, plainParts);
    if (track.artists.isEmpty()) {
        const QString shortByline = InnertubeParser::extractRunText(renderer.value(QStringLiteral("shortBylineText")).toObject());
        if (!shortByline.isEmpty()) {
            track.artists.append(ArtistRef{shortByline, QString()});
        } else if (!plainParts.isEmpty()) {
            static const QRegularExpression yearOnlyRe(QStringLiteral(R"(^\d{4}$)"));
            if (!yearOnlyRe.match(plainParts.first().trimmed()).hasMatch()) {
                track.artists.append(ArtistRef{plainParts.first().trimmed(), QString()});
            }
        }
    }

    const QJsonArray menuItems = renderer.value(QStringLiteral("menu"))
                                     .toObject()
                                     .value(QStringLiteral("menuRenderer"))
                                     .toObject()
                                     .value(QStringLiteral("items"))
                                     .toArray();
    for (const auto &itemVal : menuItems) {
        const QJsonObject browseEp = itemVal.toObject()
                                         .value(QStringLiteral("menuNavigationItemRenderer"))
                                         .toObject()
                                         .value(QStringLiteral("navigationEndpoint"))
                                         .toObject()
                                         .value(QStringLiteral("browseEndpoint"))
                                         .toObject();
        const QString browseId = browseEp.value(QStringLiteral("browseId")).toString();
        if (browseId.isEmpty()) {
            continue;
        }
        const QString pageType = browseEp.value(QStringLiteral("browseEndpointContextSupportedConfigs"))
                                     .toObject()
                                     .value(QStringLiteral("browseEndpointContextMusicConfig"))
                                     .toObject()
                                     .value(QStringLiteral("pageType"))
                                     .toString();
        if (track.album.browseId.isEmpty()
            && (pageType == QStringLiteral("MUSIC_PAGE_TYPE_ALBUM")
                || browseId.startsWith(QStringLiteral("MPREb_")))) {
            track.album.browseId = browseId;
        } else if (!track.artists.isEmpty() && track.artists.first().browseId.isEmpty()
                   && pageType == QStringLiteral("MUSIC_PAGE_TYPE_ARTIST")) {
            track.artists[0].browseId = browseId;
        }
    }
    return track;
}

QString extractCreditsBrowseId(const QJsonObject &renderer)
{
    const QJsonArray items = renderer.value(QStringLiteral("menu"))
                                 .toObject()
                                 .value(QStringLiteral("menuRenderer"))
                                 .toObject()
                                 .value(QStringLiteral("items"))
                                 .toArray();
    for (const auto &itemVal : items) {
        const QJsonObject navItem = itemVal.toObject().value(QStringLiteral("menuNavigationItemRenderer")).toObject();
        if (navItem.isEmpty()) {
            continue;
        }
        const QJsonObject browseEp = navItem.value(QStringLiteral("navigationEndpoint"))
                                         .toObject()
                                         .value(QStringLiteral("browseEndpoint"))
                                         .toObject();
        const QString browseId = browseEp.value(QStringLiteral("browseId")).toString();
        if (browseId.isEmpty()) {
            continue;
        }
        const QString pageType = browseEp.value(QStringLiteral("browseEndpointContextSupportedConfigs"))
                                     .toObject()
                                     .value(QStringLiteral("browseEndpointContextMusicConfig"))
                                     .toObject()
                                     .value(QStringLiteral("pageType"))
                                     .toString();
        const QString iconType = navItem.value(QStringLiteral("icon"))
                                     .toObject()
                                     .value(QStringLiteral("iconType"))
                                     .toString();
        const QString text = InnertubeParser::extractRunText(navItem.value(QStringLiteral("text")).toObject());
        if (browseId.startsWith(QStringLiteral("MPTC"))
            || pageType == QStringLiteral("MUSIC_PAGE_TYPE_TRACK_CREDITS")
            || iconType == QStringLiteral("PEOPLE_GROUP")
            || text.contains(QStringLiteral("credit"), Qt::CaseInsensitive)) {
            return browseId;
        }
    }
    return QString();
}

void addMergedCredit(QList<TrackCredit> &entries, const QString &rawRole, const QString &rawValue)
{
    const QString role = rawRole.trimmed();
    QString val = rawValue.trimmed();
    if (role.isEmpty() || val.isEmpty()) {
        return;
    }

    QStringList parts;
    for (const QString &line : val.split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty() && !parts.contains(trimmed, Qt::CaseInsensitive)) {
            parts.append(trimmed);
        }
    }
    if (parts.isEmpty()) {
        return;
    }
    val = parts.join(QStringLiteral(", "));

    for (TrackCredit &existing : entries) {
        if (existing.role.compare(role, Qt::CaseInsensitive) == 0) {
            QStringList merged = existing.value.split(QStringLiteral(", "), Qt::SkipEmptyParts);
            for (const QString &p : parts) {
                if (!merged.contains(p, Qt::CaseInsensitive)) {
                    merged.append(p);
                }
            }
            existing.value = merged.join(QStringLiteral(", "));
            return;
        }
    }
    entries.append(TrackCredit{role, val});
}

QString normalizeCreditRoleName(const QString &rawRole)
{
    const QString low = rawRole.trimmed().toLower();
    if (low == QStringLiteral("music metadata provided by")
        || low == QStringLiteral("source / label")
        || low == QStringLiteral("label")
        || low == QStringLiteral("phonographic copyright")) {
        return QStringLiteral("Source / Label");
    }
    if (low == QStringLiteral("performed by")
        || low == QStringLiteral("associated performer")
        || low == QStringLiteral("main artist")
        || low == QStringLiteral("performer")) {
        return QStringLiteral("Performed by");
    }
    if (low == QStringLiteral("produced by")
        || low == QStringLiteral("producer")) {
        return QStringLiteral("Produced by");
    }
    if (low == QStringLiteral("written by")
        || low == QStringLiteral("composer")
        || low == QStringLiteral("lyricist")
        || low == QStringLiteral("writer")
        || low == QStringLiteral("songwriter")
        || low == QStringLiteral("author")) {
        return QStringLiteral("Written by");
    }
    if (low == QStringLiteral("released on")
        || low == QStringLiteral("release date")) {
        return QStringLiteral("Release Date");
    }
    return rawRole.trimmed();
}

} // namespace

QString InnertubeParser::extractRunText(const QJsonObject &runsOwner)
{
    if (runsOwner.contains(QStringLiteral("simpleText"))) {
        return runsOwner.value(QStringLiteral("simpleText")).toString();
    }
    const QJsonArray runs = runsOwner.value(QStringLiteral("runs")).toArray();
    QString out;
    for (const auto &val : runs) {
        out.append(val.toObject().value(QStringLiteral("text")).toString());
    }
    return out;
}

int InnertubeParser::parseDurationToSeconds(const QString &text)
{
    static const QRegularExpression re(QStringLiteral(R"(^(?:(\d+):)?(\d{1,2}):(\d{2})$)"));
    const auto match = re.match(text.trimmed());
    if (!match.hasMatch()) {
        return 0;
    }
    const int hours = match.captured(1).isEmpty() ? 0 : match.captured(1).toInt();
    const int minutes = match.captured(2).toInt();
    const int seconds = match.captured(3).toInt();
    return hours * 3600 + minutes * 60 + seconds;
}

QString InnertubeParser::normalizeEditionTitle(const QString &title)
{
    QString s = title;
    static const QRegularExpression bracketedEditionRe(
        QStringLiteral(R"([\(\[]\s*(?:clean|edited|censored|explicit|radio\s*edit)(?:\s*(?:version|edition|edit))?\s*[\)\]])"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression dashEditionRe(
        QStringLiteral(R"(\s*[-–—]\s*(?:clean|edited|censored|explicit|radio\s*edit)(?:\s*(?:version|edition|edit))?\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression nonAlnum(QStringLiteral(R"([^\p{L}\p{N}]+)"));

    s.remove(bracketedEditionRe);
    s.remove(dashEditionRe);
    s = s.toLower();
    s.replace(nonAlnum, QStringLiteral(" "));
    return s.simplified();
}

QString InnertubeParser::normalizeArtistName(const QString &name)
{
    QString s = name.toLower();
    static const QRegularExpression nonAlnum(QStringLiteral(R"([^\p{L}\p{N}]+)"));
    s.replace(nonAlnum, QStringLiteral(" "));
    return s.simplified();
}

int InnertubeParser::explicitAudioScore(bool isExplicit, bool isVideo)
{
    if (isExplicit && !isVideo) {
        return 4;
    }
    if (isExplicit && isVideo) {
        return 3;
    }
    if (!isExplicit && !isVideo) {
        return 2;
    }
    return 1;
}

bool InnertubeParser::isVideoThumbnailUrl(const QString &url)
{
    if (url.isEmpty()) {
        return false;
    }
    const QUrl parsed(url);
    const QString host = parsed.host().toLower();
    if (host == QStringLiteral("i.ytimg.com")
        || host == QStringLiteral("i9.ytimg.com")
        || host == QStringLiteral("img.youtube.com")
        || host.endsWith(QStringLiteral(".ytimg.com"))) {
        return true;
    }
    static const QRegularExpression whRe(QStringLiteral("=w(\\d+)-h(\\d+)"),
                                         QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = whRe.match(url);
    if (m.hasMatch()) {
        const int w = m.captured(1).toInt();
        const int h = m.captured(2).toInt();
        if (w > 0 && h > 0 && static_cast<double>(w) > static_cast<double>(h) * 1.2) {
            return true;
        }
    }
    return false;
}

HomePageData InnertubeParser::parseHome(const QJsonObject &root)
{
    HomePageData page;
    const QJsonObject sectionList = findSectionListRenderer(root);
    page.chips = parseChips(sectionList);
    page.continuation = extractContinuationFromArray(sectionList.value(QStringLiteral("continuations")).toArray());

    const QJsonArray contents = sectionList.value(QStringLiteral("contents")).toArray();
    for (const auto &val : contents) {
        const QJsonObject obj = val.toObject();
        if (obj.contains(QStringLiteral("musicCarouselShelfRenderer"))) {
            HomeShelf shelf = parseCarouselShelf(obj.value(QStringLiteral("musicCarouselShelfRenderer")).toObject());
            if (!shelf.items.isEmpty()) {
                page.shelves.append(std::move(shelf));
            }
        } else if (obj.contains(QStringLiteral("musicShelfRenderer"))) {
            HomeShelf shelf = parseMusicShelf(obj.value(QStringLiteral("musicShelfRenderer")).toObject());
            if (!shelf.items.isEmpty()) {
                page.shelves.append(std::move(shelf));
            }
        } else if (obj.contains(QStringLiteral("gridRenderer"))) {
            HomeShelf shelf;
            const QJsonObject grid = obj.value(QStringLiteral("gridRenderer")).toObject();
            shelf.title = extractRunText(grid.value(QStringLiteral("header")).toObject()
                                             .value(QStringLiteral("gridHeaderRenderer")).toObject()
                                             .value(QStringLiteral("title")).toObject());
            for (const auto &itemVal : grid.value(QStringLiteral("items")).toArray()) {
                const QJsonObject itemObj = itemVal.toObject();
                if (itemObj.contains(QStringLiteral("musicTwoRowItemRenderer"))) {
                    shelf.items.append(parseTwoRowItem(itemObj.value(QStringLiteral("musicTwoRowItemRenderer")).toObject()));
                } else if (itemObj.contains(QStringLiteral("musicNavigationButtonRenderer"))) {
                    shelf.items.append(parseNavigationButton(itemObj.value(QStringLiteral("musicNavigationButtonRenderer")).toObject()));
                }
            }
            deduplicateShelfItemsPreferExplicit(shelf.items);
            if (!shelf.items.isEmpty()) {
                page.shelves.append(std::move(shelf));
            }
        }
    }
    return page;
}

bool isVideosShelfTitle(const QString &title)
{
    const QString low = title.trimmed().toLower();
    return low == QStringLiteral("videos") || low == QStringLiteral("music videos");
}

int shelfCategoryPriority(const HomeShelf &shelf)
{
    const QString low = shelf.title.trimmed().toLower();
    if (low.contains(QStringLiteral("album")) || low.contains(QStringLiteral("single"))
        || low == QStringLiteral("ep") || low == QStringLiteral("eps")) {
        return 0;
    }
    if (low.contains(QStringLiteral("artist"))) {
        return 1;
    }
    if (low.contains(QStringLiteral("playlist"))) {
        return 2;
    }
    int albums = 0;
    int artists = 0;
    int playlists = 0;
    for (const auto &it : shelf.items) {
        if (it.kind == ShelfItem::Kind::Album) {
            ++albums;
        } else if (it.kind == ShelfItem::Kind::Artist) {
            ++artists;
        } else if (it.kind == ShelfItem::Kind::Playlist) {
            ++playlists;
        }
    }
    if (albums > 0 && albums >= artists && albums >= playlists) {
        return 0;
    }
    if (artists > 0 && artists >= albums && artists >= playlists) {
        return 1;
    }
    if (playlists > 0 && playlists >= albums && playlists >= artists) {
        return 2;
    }
    return 3;
}

void routeSearchShelf(const HomeShelf &shelf, SearchResultsData &results)
{
    if (shelf.items.isEmpty()) {
        return;
    }
    const bool videosByTitle = isVideosShelfTitle(shelf.title);
    bool allVideos = true;
    for (const auto &item : shelf.items) {
        if (!item.isVideo) {
            allVideos = false;
            break;
        }
    }
    const bool treatAsVideos = videosByTitle
                               || (shelf.isTrackShelf && allVideos
                                   && shelf.title.trimmed().compare(QStringLiteral("Songs"), Qt::CaseInsensitive) != 0);
    if (treatAsVideos) {
        QSet<QString> seenIds;
        for (const auto &existing : std::as_const(results.videoTracks)) {
            if (!existing.videoId.isEmpty()) {
                seenIds.insert(existing.videoId);
            }
        }
        for (const auto &item : shelf.items) {
            TrackItem t = item.toTrackItem();
            t.isVideo = true;
            if (!t.videoId.isEmpty()) {
                if (seenIds.contains(t.videoId)) {
                    continue;
                }
                seenIds.insert(t.videoId);
            }
            if (t.isValid()) {
                results.videoTracks.append(std::move(t));
            }
        }
        return;
    }
    if (shelf.isTrackShelf) {
        for (const auto &item : shelf.items) {
            TrackItem t = item.toTrackItem();
            if (t.isValid()) {
                results.tracks.append(std::move(t));
            }
        }
        return;
    }
    results.shelves.append(shelf);
}

QString extractWatchMusicVideoType(const QJsonObject &rli)
{
    const QJsonObject playNav = rli.value(QStringLiteral("overlay"))
                                    .toObject()
                                    .value(QStringLiteral("musicItemThumbnailOverlayRenderer"))
                                    .toObject()
                                    .value(QStringLiteral("content"))
                                    .toObject()
                                    .value(QStringLiteral("musicPlayButtonRenderer"))
                                    .toObject()
                                    .value(QStringLiteral("playNavigationEndpoint"))
                                    .toObject();
    QJsonObject watchEp = playNav.value(QStringLiteral("watchEndpoint")).toObject();
    if (watchEp.isEmpty()) {
        const QJsonArray col0Runs = rli.value(QStringLiteral("flexColumns")).toArray().first().toObject()
                                        .value(QStringLiteral("musicResponsiveListItemFlexColumnRenderer")).toObject()
                                        .value(QStringLiteral("text")).toObject()
                                        .value(QStringLiteral("runs")).toArray();
        if (!col0Runs.isEmpty()) {
            watchEp = col0Runs.first().toObject()
                          .value(QStringLiteral("navigationEndpoint")).toObject()
                          .value(QStringLiteral("watchEndpoint")).toObject();
        }
    }
    return watchEp.value(QStringLiteral("watchEndpointMusicSupportedConfigs"))
        .toObject()
        .value(QStringLiteral("watchEndpointMusicConfig"))
        .toObject()
        .value(QStringLiteral("musicVideoType"))
        .toString();
}

QPair<QString, QString> extractPrimaryBrowseEndpoint(const QJsonObject &rli)
{
    QJsonObject browseEp = rli.value(QStringLiteral("navigationEndpoint"))
                               .toObject()
                               .value(QStringLiteral("browseEndpoint"))
                               .toObject();
    if (browseEp.isEmpty()) {
        const QJsonArray col0Runs = rli.value(QStringLiteral("flexColumns")).toArray().first().toObject()
                                        .value(QStringLiteral("musicResponsiveListItemFlexColumnRenderer")).toObject()
                                        .value(QStringLiteral("text")).toObject()
                                        .value(QStringLiteral("runs")).toArray();
        if (!col0Runs.isEmpty()) {
            browseEp = col0Runs.first().toObject()
                           .value(QStringLiteral("navigationEndpoint")).toObject()
                           .value(QStringLiteral("browseEndpoint")).toObject();
        }
    }
    const QString browseId = browseEp.value(QStringLiteral("browseId")).toString();
    const QString pageType = browseEp.value(QStringLiteral("browseEndpointContextSupportedConfigs"))
                                 .toObject()
                                 .value(QStringLiteral("browseEndpointContextMusicConfig"))
                                 .toObject()
                                 .value(QStringLiteral("pageType"))
                                 .toString();
    return {pageType, browseId};
}

QString extractResponsiveSubtitleKindTag(const QJsonObject &rli)
{
    const QJsonArray flexCols = rli.value(QStringLiteral("flexColumns")).toArray();
    if (flexCols.size() < 2) {
        return QString();
    }
    const QJsonArray runs = flexCols.at(1).toObject()
                                .value(QStringLiteral("musicResponsiveListItemFlexColumnRenderer")).toObject()
                                .value(QStringLiteral("text")).toObject()
                                .value(QStringLiteral("runs")).toArray();
    if (runs.isEmpty()) {
        return QString();
    }
    return runs.first().toObject().value(QStringLiteral("text")).toString().trimmed().toLower();
}

bool isPodcastSearchItem(const QString &musicVideoType,
                         const QString &pageType,
                         const QString &browseId,
                         const QString &subtitleTag)
{
    return musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_PODCAST_EPISODE")
           || pageType == QStringLiteral("MUSIC_PAGE_TYPE_PODCAST_SHOW_DETAIL_PAGE")
           || browseId.startsWith(QStringLiteral("MPSP"))
           || subtitleTag == QStringLiteral("episode")
           || subtitleTag == QStringLiteral("podcast");
}

ShelfItem parseMusicCardShelfTopItem(const QJsonObject &card)
{
    ShelfItem top;
    top.title = InnertubeParser::extractRunText(card.value(QStringLiteral("title")).toObject());
    top.subtitle = InnertubeParser::extractRunText(card.value(QStringLiteral("subtitle")).toObject());
    top.thumbnailUrl = bestThumbnailUrl(card.value(QStringLiteral("thumbnail")).toObject());
    top.isExplicit = hasExplicitBadge(card.value(QStringLiteral("subtitleBadges")).toArray())
                     || hasExplicitBadge(card.value(QStringLiteral("badges")).toArray());
    QStringList topPlainParts;
    parseRunsMetadata(card.value(QStringLiteral("subtitle")).toObject().value(QStringLiteral("runs")).toArray(),
                      top.artists, top.album, top.durationSeconds, top.durationText, topPlainParts);

    QJsonObject onTap = card.value(QStringLiteral("onTap")).toObject();
    if (!onTap.contains(QStringLiteral("watchEndpoint")) && !onTap.contains(QStringLiteral("browseEndpoint"))) {
        const QJsonArray titleRuns = card.value(QStringLiteral("title")).toObject().value(QStringLiteral("runs")).toArray();
        if (!titleRuns.isEmpty()) {
            onTap = titleRuns.first().toObject().value(QStringLiteral("navigationEndpoint")).toObject();
        }
    }
    if (onTap.contains(QStringLiteral("watchEndpoint"))) {
        const QJsonObject watchEp = onTap.value(QStringLiteral("watchEndpoint")).toObject();
        top.kind = ShelfItem::Kind::Track;
        top.videoId = watchEp.value(QStringLiteral("videoId")).toString();
        top.playlistId = watchEp.value(QStringLiteral("playlistId")).toString();
        const QString musicVideoType = watchEp.value(QStringLiteral("watchEndpointMusicSupportedConfigs"))
                                           .toObject()
                                           .value(QStringLiteral("watchEndpointMusicConfig"))
                                           .toObject()
                                           .value(QStringLiteral("musicVideoType"))
                                           .toString();
        top.isVideo = (musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_OMV")
                       || musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_UGC"));
    } else if (onTap.contains(QStringLiteral("browseEndpoint"))) {
        const QJsonObject browseEp = onTap.value(QStringLiteral("browseEndpoint")).toObject();
        top.browseId = browseEp.value(QStringLiteral("browseId")).toString();
        top.params = browseEp.value(QStringLiteral("params")).toString();
        const QString pageType = browseEp.value(QStringLiteral("browseEndpointContextSupportedConfigs"))
                                     .toObject()
                                     .value(QStringLiteral("browseEndpointContextMusicConfig"))
                                     .toObject()
                                     .value(QStringLiteral("pageType"))
                                     .toString();
        top.kind = kindFromPageType(pageType, top.browseId);
    }
    return top;
}

SearchResultsData InnertubeParser::parseSearch(const QJsonObject &root)
{
    SearchResultsData results;
    QJsonObject sectionList;

    if (root.contains(QStringLiteral("continuationContents"))) {
        const QJsonObject cont = root.value(QStringLiteral("continuationContents")).toObject();
        if (cont.contains(QStringLiteral("musicShelfContinuation"))) {
            const QJsonObject shelfCont = cont.value(QStringLiteral("musicShelfContinuation")).toObject();
            const HomeShelf shelf = parseMusicShelf(shelfCont);
            results.continuation = extractContinuationFromArray(shelfCont.value(QStringLiteral("continuations")).toArray());
            routeSearchShelf(shelf, results);
            deduplicateTracksPreferExplicit(results.tracks);
            std::stable_partition(results.tracks.begin(), results.tracks.end(),
                                  [](const TrackItem &t) { return !t.isVideo; });
            return results;
        }
        sectionList = cont.value(QStringLiteral("sectionListContinuation")).toObject();
    } else {
        const QJsonArray tabs = root.value(QStringLiteral("contents"))
                                    .toObject()
                                    .value(QStringLiteral("tabbedSearchResultsRenderer"))
                                    .toObject()
                                    .value(QStringLiteral("tabs"))
                                    .toArray();
        for (const auto &tabVal : tabs) {
            const QJsonObject tab = tabVal.toObject().value(QStringLiteral("tabRenderer")).toObject();
            if (tab.value(QStringLiteral("selected")).toBool(true)) {
                sectionList = tab.value(QStringLiteral("content"))
                                  .toObject()
                                  .value(QStringLiteral("sectionListRenderer"))
                                  .toObject();
                break;
            }
        }
    }

    const QJsonArray chipArr = sectionList.value(QStringLiteral("header"))
                                   .toObject()
                                   .value(QStringLiteral("chipCloudRenderer"))
                                   .toObject()
                                   .value(QStringLiteral("chips"))
                                   .toArray();
    for (const auto &chipVal : chipArr) {
        const QJsonObject chipObj = chipVal.toObject().value(QStringLiteral("chipCloudChipRenderer")).toObject();
        SearchFilterChip chip;
        chip.label = extractRunText(chipObj.value(QStringLiteral("text")).toObject());
        chip.params = chipObj.value(QStringLiteral("navigationEndpoint"))
                          .toObject()
                          .value(QStringLiteral("searchEndpoint"))
                          .toObject()
                          .value(QStringLiteral("params"))
                          .toString();
        chip.isSelected = chipObj.value(QStringLiteral("isSelected")).toBool();
        if (!chip.label.isEmpty()) {
            results.filters.append(std::move(chip));
        }
    }

    results.continuation = extractContinuationFromArray(sectionList.value(QStringLiteral("continuations")).toArray());

    QList<ShelfItem> flatAlbums;
    QList<ShelfItem> flatArtists;
    QList<ShelfItem> flatPlaylists;
    QSet<QString> seenTrackIds;
    QSet<QString> seenVideoIds;
    QSet<QString> seenBrowseIds;

    auto appendUniqueTrack = [&results, &seenTrackIds, &seenVideoIds](TrackItem t) {
        if (!t.isValid()) {
            return;
        }
        if (t.isVideo) {
            if (!seenVideoIds.contains(t.videoId)) {
                seenVideoIds.insert(t.videoId);
                results.videoTracks.append(std::move(t));
            }
        } else {
            if (!seenTrackIds.contains(t.videoId)) {
                seenTrackIds.insert(t.videoId);
                results.tracks.append(std::move(t));
            }
        }
    };

    auto classifyFlatItem = [&](const ShelfItem &item,
                                const QString &pageType,
                                const QString &subtitleTag) {
        if (pageType == QStringLiteral("MUSIC_PAGE_TYPE_USER_CHANNEL")
            || subtitleTag == QStringLiteral("profile")) {
            return;
        }
        if (item.kind == ShelfItem::Kind::Album) {
            if (item.browseId.isEmpty() || !seenBrowseIds.contains(item.browseId)) {
                if (!item.browseId.isEmpty()) {
                    seenBrowseIds.insert(item.browseId);
                }
                flatAlbums.append(item);
            }
            return;
        }
        if (item.kind == ShelfItem::Kind::Artist) {
            if (item.browseId.isEmpty() || !seenBrowseIds.contains(item.browseId)) {
                if (!item.browseId.isEmpty()) {
                    seenBrowseIds.insert(item.browseId);
                }
                flatArtists.append(item);
            }
            return;
        }
        if (item.kind == ShelfItem::Kind::Playlist) {
            if (item.browseId.isEmpty() || !seenBrowseIds.contains(item.browseId)) {
                if (!item.browseId.isEmpty()) {
                    seenBrowseIds.insert(item.browseId);
                }
                flatPlaylists.append(item);
            }
            return;
        }
        if (item.kind == ShelfItem::Kind::Track || !item.videoId.isEmpty()) {
            TrackItem t = item.toTrackItem();
            if (subtitleTag == QStringLiteral("video")) {
                t.isVideo = true;
            }
            appendUniqueTrack(std::move(t));
        }
    };

    auto classifyFlatResponsiveItem = [&](const QJsonObject &rli) {
        const QString musicVideoType = extractWatchMusicVideoType(rli);
        const auto [pageType, browseId] = extractPrimaryBrowseEndpoint(rli);
        const QString subtitleTag = extractResponsiveSubtitleKindTag(rli);
        if (isPodcastSearchItem(musicVideoType, pageType, browseId, subtitleTag)) {
            return;
        }
        const ShelfItem item = parseResponsiveListItem(rli);
        if (pageType == QStringLiteral("MUSIC_PAGE_TYPE_USER_CHANNEL")
            || subtitleTag == QStringLiteral("profile")) {
            return;
        }
        if (item.kind == ShelfItem::Kind::Track
            || (item.kind == ShelfItem::Kind::Unknown && !item.videoId.isEmpty())) {
            TrackItem t = trackFromResponsiveListItem(rli);
            if (subtitleTag == QStringLiteral("video")) {
                t.isVideo = true;
            }
            appendUniqueTrack(std::move(t));
            return;
        }
        classifyFlatItem(item, pageType, subtitleTag);
    };

    auto handleCardShelf = [&](const QJsonObject &card) {
        ShelfItem top = parseMusicCardShelfTopItem(card);
        if (!top.title.isEmpty()) {
            if (!results.hasTopResult) {
                results.topResult = std::move(top);
                results.hasTopResult = true;
            } else {
                classifyFlatItem(top, QString(), QString());
            }
        }
        for (const auto &cVal : card.value(QStringLiteral("contents")).toArray()) {
            const QJsonObject cObj = cVal.toObject();
            if (cObj.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
                classifyFlatResponsiveItem(
                    cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject());
            }
        }
    };

    for (const auto &val : sectionList.value(QStringLiteral("contents")).toArray()) {
        const QJsonObject obj = val.toObject();
        if (obj.contains(QStringLiteral("musicCardShelfRenderer"))) {
            handleCardShelf(obj.value(QStringLiteral("musicCardShelfRenderer")).toObject());
        } else if (obj.contains(QStringLiteral("musicShelfRenderer"))) {
            const QJsonObject shelfObj = obj.value(QStringLiteral("musicShelfRenderer")).toObject();
            if (results.continuation.isEmpty()) {
                results.continuation = extractContinuationFromArray(shelfObj.value(QStringLiteral("continuations")).toArray());
            }
            HomeShelf shelf = parseMusicShelf(shelfObj);
            routeSearchShelf(shelf, results);
        } else if (obj.contains(QStringLiteral("itemSectionRenderer"))) {
            const QJsonObject itemSection = obj.value(QStringLiteral("itemSectionRenderer")).toObject();
            for (const auto &innerVal : itemSection.value(QStringLiteral("contents")).toArray()) {
                const QJsonObject inner = innerVal.toObject();
                if (inner.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
                    classifyFlatResponsiveItem(
                        inner.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject());
                } else if (inner.contains(QStringLiteral("musicShelfRenderer"))) {
                    const QJsonObject shelfObj = inner.value(QStringLiteral("musicShelfRenderer")).toObject();
                    if (results.continuation.isEmpty()) {
                        results.continuation = extractContinuationFromArray(shelfObj.value(QStringLiteral("continuations")).toArray());
                    }
                    HomeShelf shelf = parseMusicShelf(shelfObj);
                    routeSearchShelf(shelf, results);
                } else if (inner.contains(QStringLiteral("musicCardShelfRenderer"))) {
                    handleCardShelf(inner.value(QStringLiteral("musicCardShelfRenderer")).toObject());
                } else if (inner.contains(QStringLiteral("continuationItemRenderer")) && results.continuation.isEmpty()) {
                    results.continuation = inner.value(QStringLiteral("continuationItemRenderer"))
                                               .toObject()
                                               .value(QStringLiteral("continuationEndpoint"))
                                               .toObject()
                                               .value(QStringLiteral("continuationCommand"))
                                               .toObject()
                                               .value(QStringLiteral("token"))
                                               .toString();
                }
            }
        }
    }

    auto appendFlatShelf = [&results](const QString &title, QList<ShelfItem> &items) {
        if (items.isEmpty()) {
            return;
        }
        deduplicateShelfItemsPreferExplicit(items);
        HomeShelf shelf;
        shelf.title = title;
        shelf.isTrackShelf = false;
        shelf.items = std::move(items);
        results.shelves.append(std::move(shelf));
    };
    appendFlatShelf(QStringLiteral("Albums"), flatAlbums);
    appendFlatShelf(QStringLiteral("Artists"), flatArtists);
    appendFlatShelf(QStringLiteral("Playlists"), flatPlaylists);

    deduplicateTracksPreferExplicit(results.tracks);
    std::stable_partition(results.tracks.begin(), results.tracks.end(),
                          [](const TrackItem &t) { return !t.isVideo; });

    if (results.hasTopResult && (!results.topResult.isExplicit || results.topResult.isVideo)) {
        const QString topTitle = normalizeEditionTitle(results.topResult.title);
        const QString topArtist = primaryArtistKeyForShelfItem(results.topResult);
        int bestTopScore = explicitAudioScore(results.topResult.isExplicit, results.topResult.isVideo);
        auto artistsCompatible = [](const QString &a, const QString &b) {
            return a == b || a.isEmpty() || b.isEmpty();
        };

        if (!topTitle.isEmpty()) {
            if (results.topResult.kind == ShelfItem::Kind::Track
                || results.topResult.kind == ShelfItem::Kind::Unknown) {
                for (const TrackItem &t : results.tracks) {
                    const int score = explicitAudioScore(t.isExplicit, t.isVideo);
                    if (score > bestTopScore && normalizeEditionTitle(t.title) == topTitle
                        && artistsCompatible(topArtist, primaryArtistKeyForTrack(t))) {
                        ShelfItem replacement;
                        replacement.kind = ShelfItem::Kind::Track;
                        replacement.videoId = t.videoId;
                        replacement.playlistId = t.playlistId;
                        replacement.title = t.title;
                        replacement.artists = t.artists;
                        replacement.album = t.album;
                        replacement.durationText = t.durationText;
                        replacement.durationSeconds = t.durationSeconds;
                        replacement.thumbnailUrl = !t.thumbnailUrl.isEmpty()
                                                       ? t.thumbnailUrl
                                                       : results.topResult.thumbnailUrl;
                        replacement.likeStatus = t.likeStatus;
                        replacement.isExplicit = t.isExplicit;
                        replacement.isVideo = t.isVideo;

                        QStringList subParts;
                        if (!t.artists.isEmpty()) {
                            QStringList names;
                            for (const auto &a : t.artists) {
                                names.append(a.name);
                            }
                            subParts.append(names.join(QStringLiteral(", ")));
                        }
                        if (!t.album.title.isEmpty()) {
                            subParts.append(t.album.title);
                        }
                        if (!t.durationText.isEmpty()) {
                            subParts.append(t.durationText);
                        }
                        replacement.subtitle = subParts.isEmpty()
                                                   ? results.topResult.subtitle
                                                   : subParts.join(QStringLiteral(" • "));
                        results.topResult = std::move(replacement);
                        bestTopScore = score;
                    }
                }
            }

            for (const HomeShelf &shelf : results.shelves) {
                for (const ShelfItem &s : shelf.items) {
                    const int score = explicitAudioScore(s.isExplicit, s.isVideo);
                    if (score > bestTopScore && s.kind == results.topResult.kind
                        && normalizeEditionTitle(s.title) == topTitle
                        && artistsCompatible(topArtist, primaryArtistKeyForShelfItem(s))) {
                        ShelfItem replacement = s;
                        if (replacement.thumbnailUrl.isEmpty()) {
                            replacement.thumbnailUrl = results.topResult.thumbnailUrl;
                        }
                        results.topResult = std::move(replacement);
                        bestTopScore = score;
                    }
                }
            }
        }
    }

    // Remove obvious duplicate of Top Result from the Songs list
    if (results.hasTopResult && results.topResult.kind == ShelfItem::Kind::Track && results.tracks.size() > 1) {
        const QString topTitle = normalizeEditionTitle(results.topResult.title);
        const QString topArtist = primaryArtistKeyForShelfItem(results.topResult);
        results.tracks.removeIf([&](const TrackItem &t) {
            if (!results.topResult.videoId.isEmpty() && t.videoId == results.topResult.videoId) {
                return true;
            }
            if (!topTitle.isEmpty() && !topArtist.isEmpty()
                && normalizeEditionTitle(t.title) == topTitle
                && primaryArtistKeyForTrack(t) == topArtist) {
                return true;
            }
            return false;
        });
    }

    // Deterministic section order: Albums -> Artists -> Playlists -> Other
    std::stable_sort(results.shelves.begin(), results.shelves.end(),
                     [](const HomeShelf &a, const HomeShelf &b) {
                         return shelfCategoryPriority(a) < shelfCategoryPriority(b);
                     });

    return results;
}

QList<TrackItem> InnertubeParser::parseSearchAllTracks(const QJsonObject &root)
{
    QJsonObject sectionList;
    if (root.contains(QStringLiteral("continuationContents"))) {
        sectionList = root.value(QStringLiteral("continuationContents"))
                          .toObject()
                          .value(QStringLiteral("sectionListContinuation"))
                          .toObject();
    } else {
        const QJsonArray tabs = root.value(QStringLiteral("contents"))
                                    .toObject()
                                    .value(QStringLiteral("tabbedSearchResultsRenderer"))
                                    .toObject()
                                    .value(QStringLiteral("tabs"))
                                    .toArray();
        for (const auto &tabVal : tabs) {
            const QJsonObject tab = tabVal.toObject().value(QStringLiteral("tabRenderer")).toObject();
            if (tab.value(QStringLiteral("selected")).toBool(true)) {
                sectionList = tab.value(QStringLiteral("content"))
                                  .toObject()
                                  .value(QStringLiteral("sectionListRenderer"))
                                  .toObject();
                break;
            }
        }
    }

    QList<TrackItem> all;
    QSet<QString> seenVideoIds;
    auto appendUnique = [&all, &seenVideoIds](TrackItem t) {
        if (!t.isValid() || seenVideoIds.contains(t.videoId)) {
            return;
        }
        seenVideoIds.insert(t.videoId);
        all.append(std::move(t));
    };

    for (const auto &val : sectionList.value(QStringLiteral("contents")).toArray()) {
        const QJsonObject obj = val.toObject();
        if (obj.contains(QStringLiteral("musicCardShelfRenderer"))) {
            const QJsonObject card = obj.value(QStringLiteral("musicCardShelfRenderer")).toObject();
            QJsonObject onTap = card.value(QStringLiteral("onTap")).toObject();
            if (!onTap.contains(QStringLiteral("watchEndpoint")) && !onTap.contains(QStringLiteral("browseEndpoint"))) {
                const QJsonArray titleRuns = card.value(QStringLiteral("title")).toObject().value(QStringLiteral("runs")).toArray();
                if (!titleRuns.isEmpty()) {
                    onTap = titleRuns.first().toObject().value(QStringLiteral("navigationEndpoint")).toObject();
                }
            }
            if (onTap.contains(QStringLiteral("watchEndpoint"))) {
                const QJsonObject watchEp = onTap.value(QStringLiteral("watchEndpoint")).toObject();
                TrackItem topTrack;
                topTrack.videoId = watchEp.value(QStringLiteral("videoId")).toString();
                topTrack.playlistId = watchEp.value(QStringLiteral("playlistId")).toString();
                topTrack.title = extractRunText(card.value(QStringLiteral("title")).toObject());
                topTrack.thumbnailUrl = bestThumbnailUrl(card.value(QStringLiteral("thumbnail")).toObject());
                topTrack.isExplicit = hasExplicitBadge(card.value(QStringLiteral("subtitleBadges")).toArray())
                                      || hasExplicitBadge(card.value(QStringLiteral("badges")).toArray());
                const QString musicVideoType = watchEp.value(QStringLiteral("watchEndpointMusicSupportedConfigs"))
                                                   .toObject()
                                                   .value(QStringLiteral("watchEndpointMusicConfig"))
                                                   .toObject()
                                                   .value(QStringLiteral("musicVideoType"))
                                                   .toString();
                topTrack.isVideo = (musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_OMV")
                                    || musicVideoType == QStringLiteral("MUSIC_VIDEO_TYPE_UGC"));
                QStringList plainParts;
                parseRunsMetadata(card.value(QStringLiteral("subtitle")).toObject().value(QStringLiteral("runs")).toArray(),
                                  topTrack.artists, topTrack.album, topTrack.durationSeconds, topTrack.durationText, plainParts);
                appendUnique(std::move(topTrack));
            }

            for (const auto &cVal : card.value(QStringLiteral("contents")).toArray()) {
                const QJsonObject cObj = cVal.toObject();
                if (cObj.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
                    appendUnique(trackFromResponsiveListItem(
                        cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject()));
                }
            }
        } else if (obj.contains(QStringLiteral("musicShelfRenderer"))) {
            const QJsonObject shelf = obj.value(QStringLiteral("musicShelfRenderer")).toObject();
            for (const auto &cVal : shelf.value(QStringLiteral("contents")).toArray()) {
                const QJsonObject cObj = cVal.toObject();
                if (cObj.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
                    const QJsonObject rli = cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject();
                    const QString mvType = extractWatchMusicVideoType(rli);
                    const auto [pageType, browseId] = extractPrimaryBrowseEndpoint(rli);
                    if (!isPodcastSearchItem(mvType, pageType, browseId, extractResponsiveSubtitleKindTag(rli))) {
                        appendUnique(trackFromResponsiveListItem(rli));
                    }
                }
            }
        } else if (obj.contains(QStringLiteral("itemSectionRenderer"))) {
            const QJsonObject itemSection = obj.value(QStringLiteral("itemSectionRenderer")).toObject();
            for (const auto &innerVal : itemSection.value(QStringLiteral("contents")).toArray()) {
                const QJsonObject inner = innerVal.toObject();
                if (inner.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
                    const QJsonObject rli = inner.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject();
                    const QString mvType = extractWatchMusicVideoType(rli);
                    const auto [pageType, browseId] = extractPrimaryBrowseEndpoint(rli);
                    const QString subTag = extractResponsiveSubtitleKindTag(rli);
                    if (!isPodcastSearchItem(mvType, pageType, browseId, subTag)) {
                        TrackItem t = trackFromResponsiveListItem(rli);
                        if (subTag == QStringLiteral("video")) {
                            t.isVideo = true;
                        }
                        appendUnique(std::move(t));
                    }
                } else if (inner.contains(QStringLiteral("musicShelfRenderer"))) {
                    const QJsonObject shelf = inner.value(QStringLiteral("musicShelfRenderer")).toObject();
                    for (const auto &cVal : shelf.value(QStringLiteral("contents")).toArray()) {
                        const QJsonObject cObj = cVal.toObject();
                        if (cObj.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
                            const QJsonObject rli = cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject();
                            const QString mvType = extractWatchMusicVideoType(rli);
                            const auto [pageType, browseId] = extractPrimaryBrowseEndpoint(rli);
                            if (!isPodcastSearchItem(mvType, pageType, browseId, extractResponsiveSubtitleKindTag(rli))) {
                                appendUnique(trackFromResponsiveListItem(rli));
                            }
                        }
                    }
                }
            }
        }
    }
    return all;
}

QList<SearchSuggestion> InnertubeParser::parseSearchSuggestions(const QJsonObject &root)
{
    QList<SearchSuggestion> list;
    const QJsonArray contents = root.value(QStringLiteral("contents")).toArray();
    for (const auto &sectionVal : contents) {
        const QJsonArray suggestions = sectionVal.toObject()
                                           .value(QStringLiteral("searchSuggestionsSectionRenderer"))
                                           .toObject()
                                           .value(QStringLiteral("contents"))
                                           .toArray();
        for (const auto &itemVal : suggestions) {
            const QJsonObject item = itemVal.toObject();
            if (item.contains(QStringLiteral("searchSuggestionRenderer"))) {
                const QJsonObject sug = item.value(QStringLiteral("searchSuggestionRenderer")).toObject();
                const QString q = extractRunText(sug.value(QStringLiteral("suggestion")).toObject());
                if (!q.isEmpty()) {
                    list.append(SearchSuggestion{q, false});
                }
            } else if (item.contains(QStringLiteral("historySuggestionRenderer"))) {
                const QJsonObject sug = item.value(QStringLiteral("historySuggestionRenderer")).toObject();
                const QString q = extractRunText(sug.value(QStringLiteral("suggestion")).toObject());
                if (!q.isEmpty()) {
                    list.append(SearchSuggestion{q, true});
                }
            }
        }
    }
    return list;
}

BrowseDetailData InnertubeParser::parseBrowseDetail(const QJsonObject &root, const QString &browseId)
{
    BrowseDetailData detail;
    detail.browseId = browseId;
    detail.isArtist = browseId.startsWith(QStringLiteral("UC"));
    detail.isAlbum = browseId.startsWith(QStringLiteral("MPREb_"));
    detail.isPlaylist = browseId.startsWith(QStringLiteral("VL")) || browseId.startsWith(QStringLiteral("PL"))
                        || browseId.startsWith(QStringLiteral("LM")) || browseId == QStringLiteral("FEmusic_liked_videos")
                        || browseId == QStringLiteral("FEmusic_history");

    // Parse header (either root.header or twoColumnBrowseResultsRenderer.tabs[0]...header)
    QJsonObject header = root.value(QStringLiteral("header")).toObject();
    const QJsonObject twoCol = root.value(QStringLiteral("contents"))
                                   .toObject()
                                   .value(QStringLiteral("twoColumnBrowseResultsRenderer"))
                                   .toObject();
    if (header.isEmpty() && !twoCol.isEmpty()) {
        const QJsonArray tabs = twoCol.value(QStringLiteral("tabs")).toArray();
        if (!tabs.isEmpty()) {
            const QJsonObject primarySection = tabs.first()
                                                   .toObject()
                                                   .value(QStringLiteral("tabRenderer"))
                                                   .toObject()
                                                   .value(QStringLiteral("content"))
                                                   .toObject()
                                                   .value(QStringLiteral("sectionListRenderer"))
                                                   .toObject();
            const QJsonArray primaryContents = primarySection.value(QStringLiteral("contents")).toArray();
            if (!primaryContents.isEmpty()) {
                header = primaryContents.first().toObject();
            }
        }
    }

    QList<ArtistRef> artistFallback;
    auto extractTypedArtists = [](const QJsonArray &runs) {
        QList<ArtistRef> out;
        AlbumRef dummyAlbum;
        int dummyDur = 0;
        QString dummyDurText;
        QStringList dummyPlain;
        parseRunsMetadata(runs, out, dummyAlbum, dummyDur, dummyDurText, dummyPlain);
        return out;
    };

    if (header.contains(QStringLiteral("musicResponsiveHeaderRenderer"))) {
        const QJsonObject h = header.value(QStringLiteral("musicResponsiveHeaderRenderer")).toObject();
        detail.title = extractRunText(h.value(QStringLiteral("title")).toObject());
        detail.subtitle = extractRunText(h.value(QStringLiteral("subtitle")).toObject());
        detail.secondSubtitle = extractRunText(h.value(QStringLiteral("secondSubtitle")).toObject());
        detail.isExplicit = hasExplicitBadge(h.value(QStringLiteral("subtitleBadges")).toArray())
                            || hasExplicitBadge(h.value(QStringLiteral("badges")).toArray());
        detail.description = extractRunText(h.value(QStringLiteral("description"))
                                                .toObject()
                                                .value(QStringLiteral("musicDescriptionShelfRenderer"))
                                                .toObject()
                                                .value(QStringLiteral("description"))
                                                .toObject());
        detail.thumbnailUrl = bestThumbnailUrl(h.value(QStringLiteral("thumbnail")).toObject());
        const QJsonArray strapRuns = h.value(QStringLiteral("straplineTextOne")).toObject().value(QStringLiteral("runs")).toArray();
        artistFallback = extractTypedArtists(strapRuns);
        if (artistFallback.isEmpty()) {
            for (const auto &runVal : strapRuns) {
                const QString text = runVal.toObject().value(QStringLiteral("text")).toString().trimmed();
                if (!text.isEmpty() && text != QStringLiteral("•") && text != QStringLiteral("&")) {
                    artistFallback.append(ArtistRef{text, QString()});
                }
            }
        }
        if (artistFallback.isEmpty()) {
            artistFallback = extractTypedArtists(h.value(QStringLiteral("subtitle")).toObject().value(QStringLiteral("runs")).toArray());
        }
        for (const auto &btnVal : h.value(QStringLiteral("buttons")).toArray()) {
            const QJsonObject btn = btnVal.toObject();
            if (btn.contains(QStringLiteral("musicPlayButtonRenderer"))) {
                const QJsonObject watch = btn.value(QStringLiteral("musicPlayButtonRenderer"))
                                              .toObject()
                                              .value(QStringLiteral("playNavigationEndpoint"))
                                              .toObject()
                                              .value(QStringLiteral("watchPlaylistEndpoint"))
                                              .toObject();
                detail.playlistId = watch.value(QStringLiteral("playlistId")).toString();
            }
        }
    } else if (header.contains(QStringLiteral("musicDetailHeaderRenderer"))) {
        const QJsonObject h = header.value(QStringLiteral("musicDetailHeaderRenderer")).toObject();
        detail.title = extractRunText(h.value(QStringLiteral("title")).toObject());
        detail.subtitle = extractRunText(h.value(QStringLiteral("subtitle")).toObject());
        detail.secondSubtitle = extractRunText(h.value(QStringLiteral("secondSubtitle")).toObject());
        detail.isExplicit = hasExplicitBadge(h.value(QStringLiteral("subtitleBadges")).toArray())
                            || hasExplicitBadge(h.value(QStringLiteral("badges")).toArray());
        detail.description = extractRunText(h.value(QStringLiteral("description")).toObject());
        detail.thumbnailUrl = bestThumbnailUrl(h.value(QStringLiteral("thumbnail")).toObject());
        artistFallback = extractTypedArtists(h.value(QStringLiteral("subtitle")).toObject().value(QStringLiteral("runs")).toArray());
    } else if (header.contains(QStringLiteral("musicImmersiveHeaderRenderer"))) {
        const QJsonObject h = header.value(QStringLiteral("musicImmersiveHeaderRenderer")).toObject();
        detail.isArtist = true;
        detail.title = extractRunText(h.value(QStringLiteral("title")).toObject());
        if (!detail.title.isEmpty()) {
            artistFallback = {ArtistRef{detail.title, detail.browseId}};
        }
        detail.description = extractRunText(h.value(QStringLiteral("description")).toObject());
        detail.thumbnailUrl = bestThumbnailUrl(h.value(QStringLiteral("thumbnail")).toObject());
        detail.playlistId = h.value(QStringLiteral("playButton"))
                                .toObject()
                                .value(QStringLiteral("buttonRenderer"))
                                .toObject()
                                .value(QStringLiteral("navigationEndpoint"))
                                .toObject()
                                .value(QStringLiteral("watchEndpoint"))
                                .toObject()
                                .value(QStringLiteral("playlistId"))
                                .toString();
        detail.radioPlaylistId = h.value(QStringLiteral("startRadioButton"))
                                     .toObject()
                                     .value(QStringLiteral("buttonRenderer"))
                                     .toObject()
                                     .value(QStringLiteral("navigationEndpoint"))
                                     .toObject()
                                     .value(QStringLiteral("watchEndpoint"))
                                     .toObject()
                                     .value(QStringLiteral("playlistId"))
                                     .toString();
        const QJsonObject subBtn = h.value(QStringLiteral("subscriptionButton"))
                                       .toObject()
                                       .value(QStringLiteral("subscribeButtonRenderer"))
                                       .toObject();
        if (!subBtn.isEmpty()) {
            detail.isSubscribed = subBtn.value(QStringLiteral("subscribed")).toBool();
            detail.subscribeChannelId = subBtn.value(QStringLiteral("channelId")).toString();
        }
    } else if (header.contains(QStringLiteral("musicVisualHeaderRenderer"))) {
        const QJsonObject h = header.value(QStringLiteral("musicVisualHeaderRenderer")).toObject();
        detail.isArtist = true;
        detail.title = extractRunText(h.value(QStringLiteral("title")).toObject());
        if (!detail.title.isEmpty()) {
            artistFallback = {ArtistRef{detail.title, detail.browseId}};
        }
        detail.thumbnailUrl = bestThumbnailUrl(h.value(QStringLiteral("thumbnail")).toObject());
    } else if (header.contains(QStringLiteral("musicHeaderRenderer"))) {
        const QJsonObject h = header.value(QStringLiteral("musicHeaderRenderer")).toObject();
        detail.title = extractRunText(h.value(QStringLiteral("title")).toObject());
    }

    if (detail.playlistId.isEmpty() && browseId.startsWith(QStringLiteral("VL"))) {
        detail.playlistId = browseId.mid(2);
    }

    const QJsonObject sectionList = findSectionListRenderer(root);
    detail.continuation = extractContinuationFromArray(sectionList.value(QStringLiteral("continuations")).toArray());

    const AlbumRef albumFallback = detail.isAlbum ? AlbumRef{detail.title, detail.browseId} : AlbumRef{};
    const QList<ArtistRef> trackArtistFallback = (detail.isAlbum || detail.isArtist)
                                                     ? artistFallback
                                                     : QList<ArtistRef>{};
    auto applyDetailAlbumArt = [&detail](TrackItem &t) {
        if (!detail.thumbnailUrl.isEmpty()
            && (t.thumbnailUrl.isEmpty()
                || (detail.isAlbum
                    && !InnertubeParser::isVideoThumbnailUrl(detail.thumbnailUrl)
                    && InnertubeParser::isVideoThumbnailUrl(t.thumbnailUrl)))) {
            t.thumbnailUrl = detail.thumbnailUrl;
        }
    };
    auto extractContItemToken = [](const QJsonObject &obj) {
        return obj.value(QStringLiteral("continuationItemRenderer"))
            .toObject()
            .value(QStringLiteral("continuationEndpoint"))
            .toObject()
            .value(QStringLiteral("continuationCommand"))
            .toObject()
            .value(QStringLiteral("token"))
            .toString();
    };

    const bool isStrictLikedPlaylist = (browseId == QStringLiteral("VLLM") || browseId == QStringLiteral("LM"));
    const bool isLikedBrowse = (browseId == QStringLiteral("FEmusic_liked_videos"));
    const bool isLikedPlaylist = isStrictLikedPlaylist || isLikedBrowse;
    const bool isHistoryFeed = (browseId == QStringLiteral("FEmusic_history"));
    bool hasPlaylistShelf = false;

    const QJsonObject contContents = root.value(QStringLiteral("continuationContents")).toObject();
    if (!contContents.isEmpty()) {
        if (!isLikedPlaylist && contContents.contains(QStringLiteral("gridContinuation"))) {
            const QJsonObject gridCont = contContents.value(QStringLiteral("gridContinuation")).toObject();
            if (detail.continuation.isEmpty()) {
                detail.continuation = extractContinuationFromArray(gridCont.value(QStringLiteral("continuations")).toArray());
            }
            HomeShelf shelf;
            for (const auto &itemVal : gridCont.value(QStringLiteral("items")).toArray()) {
                const QJsonObject itemObj = itemVal.toObject();
                if (itemObj.contains(QStringLiteral("musicTwoRowItemRenderer"))) {
                    shelf.items.append(parseTwoRowItem(itemObj.value(QStringLiteral("musicTwoRowItemRenderer")).toObject()));
                } else if (itemObj.contains(QStringLiteral("musicNavigationButtonRenderer"))) {
                    shelf.items.append(parseNavigationButton(itemObj.value(QStringLiteral("musicNavigationButtonRenderer")).toObject()));
                }
            }
            deduplicateShelfItemsPreferExplicit(shelf.items);
            if (!shelf.items.isEmpty()) {
                detail.shelves.append(std::move(shelf));
            }
        }
        const bool hasPlCont = contContents.contains(QStringLiteral("musicPlaylistShelfContinuation"));
        const QJsonObject plCont = hasPlCont
                                       ? contContents.value(QStringLiteral("musicPlaylistShelfContinuation")).toObject()
                                       : ((isLikedPlaylist) ? QJsonObject()
                                                            : contContents.value(QStringLiteral("musicShelfContinuation")).toObject());
        if (!plCont.isEmpty()) {
            if (hasPlCont) {
                detail.isPlaylist = true;
            }
            if (detail.continuation.isEmpty()) {
                detail.continuation = extractContinuationFromArray(plCont.value(QStringLiteral("continuations")).toArray());
            }
            HomeShelf contShelf;
            for (const auto &cVal : plCont.value(QStringLiteral("contents")).toArray()) {
                const QJsonObject cObj = cVal.toObject();
                const QJsonObject item = cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject();
                if (!item.isEmpty()) {
                    ShelfItem s = parseResponsiveListItem(item);
                    if (!s.videoId.isEmpty()) {
                        TrackItem t = trackFromResponsiveListItem(item, albumFallback, trackArtistFallback);
                        applyDetailAlbumArt(t);
                        if (!t.setVideoId.isEmpty()) {
                            detail.isEditable = true;
                        }
                        if (t.isValid()) {
                            detail.tracks.append(std::move(t));
                        }
                    } else if (!s.browseId.isEmpty() || !s.title.isEmpty()) {
                        contShelf.items.append(std::move(s));
                    }
                } else if (detail.continuation.isEmpty()) {
                    const QString tok = extractContItemToken(cObj);
                    if (!tok.isEmpty()) {
                        detail.continuation = tok;
                    }
                }
            }
            if (!contShelf.items.isEmpty()) {
                detail.shelves.append(std::move(contShelf));
            }
        }
    }

    for (const auto &val : sectionList.value(QStringLiteral("contents")).toArray()) {
        const QJsonObject obj = val.toObject();
        if (obj.contains(QStringLiteral("musicPlaylistShelfRenderer"))) {
            const QJsonObject plShelf = obj.value(QStringLiteral("musicPlaylistShelfRenderer")).toObject();
            detail.isPlaylist = true;
            hasPlaylistShelf = true;
            if (detail.playlistId.isEmpty()) {
                detail.playlistId = plShelf.value(QStringLiteral("playlistId")).toString();
            }
            if (detail.continuation.isEmpty()) {
                detail.continuation = extractContinuationFromArray(plShelf.value(QStringLiteral("continuations")).toArray());
            }
            for (const auto &cVal : plShelf.value(QStringLiteral("contents")).toArray()) {
                const QJsonObject cObj = cVal.toObject();
                const QJsonObject item = cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject();
                if (!item.isEmpty()) {
                    TrackItem t = trackFromResponsiveListItem(item, albumFallback, trackArtistFallback);
                    applyDetailAlbumArt(t);
                    if (!t.setVideoId.isEmpty()) {
                        detail.isEditable = true;
                    }
                    if (t.isValid()) {
                        detail.tracks.append(std::move(t));
                    }
                } else if (detail.continuation.isEmpty()) {
                    const QString tok = extractContItemToken(cObj);
                    if (!tok.isEmpty()) {
                        detail.continuation = tok;
                    }
                }
            }
        } else if (obj.contains(QStringLiteral("musicShelfRenderer"))) {
            if (isStrictLikedPlaylist) {
                // Never mix "Suggestions" / recommended musicShelfRenderer tracks into Liked Songs.
                continue;
            }
            const QJsonObject mShelf = obj.value(QStringLiteral("musicShelfRenderer")).toObject();
            HomeShelf parsedShelf = parseMusicShelf(mShelf);
            const bool isSuggestionShelf = isSuggestionShelfTitle(parsedShelf.title);
            if (isLikedBrowse) {
                if (hasPlaylistShelf || isSuggestionShelf || !parsedShelf.title.isEmpty()) {
                    continue;
                }
            } else if (detail.isPlaylist && !isHistoryFeed
                       && (isSuggestionShelf || hasPlaylistShelf || !parsedShelf.title.isEmpty())) {
                if (!isSuggestionShelf && !parsedShelf.items.isEmpty()) {
                    detail.shelves.append(std::move(parsedShelf));
                }
                continue;
            }
            if (detail.continuation.isEmpty()) {
                detail.continuation = extractContinuationFromArray(mShelf.value(QStringLiteral("continuations")).toArray());
            }
            if (detail.isAlbum || detail.isPlaylist || parsedShelf.isTrackShelf) {
                for (const auto &cVal : mShelf.value(QStringLiteral("contents")).toArray()) {
                    const QJsonObject cObj = cVal.toObject();
                    const QJsonObject item = cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject();
                    if (!item.isEmpty()) {
                        TrackItem t = trackFromResponsiveListItem(item, albumFallback, trackArtistFallback);
                        applyDetailAlbumArt(t);
                        if (t.isValid()) {
                            detail.tracks.append(std::move(t));
                        }
                    } else if (detail.continuation.isEmpty()) {
                        const QString tok = extractContItemToken(cObj);
                        if (!tok.isEmpty()) {
                            detail.continuation = tok;
                        }
                    }
                }
            } else if (!parsedShelf.items.isEmpty()) {
                detail.shelves.append(std::move(parsedShelf));
            }
        } else if (obj.contains(QStringLiteral("musicCarouselShelfRenderer"))) {
            if (isLikedPlaylist) {
                continue;
            }
            HomeShelf shelf = parseCarouselShelf(obj.value(QStringLiteral("musicCarouselShelfRenderer")).toObject());
            if (!shelf.items.isEmpty()) {
                detail.shelves.append(std::move(shelf));
            }
        } else if (obj.contains(QStringLiteral("gridRenderer"))) {
            if (isLikedPlaylist) {
                continue;
            }
            HomeShelf shelf;
            const QJsonObject grid = obj.value(QStringLiteral("gridRenderer")).toObject();
            if (detail.continuation.isEmpty()) {
                detail.continuation = extractContinuationFromArray(grid.value(QStringLiteral("continuations")).toArray());
            }
            for (const auto &itemVal : grid.value(QStringLiteral("items")).toArray()) {
                const QJsonObject itemObj = itemVal.toObject();
                if (itemObj.contains(QStringLiteral("musicTwoRowItemRenderer"))) {
                    shelf.items.append(parseTwoRowItem(itemObj.value(QStringLiteral("musicTwoRowItemRenderer")).toObject()));
                } else if (itemObj.contains(QStringLiteral("musicNavigationButtonRenderer"))) {
                    shelf.items.append(parseNavigationButton(itemObj.value(QStringLiteral("musicNavigationButtonRenderer")).toObject()));
                }
            }
            deduplicateShelfItemsPreferExplicit(shelf.items);
            if (!shelf.items.isEmpty()) {
                detail.shelves.append(std::move(shelf));
            }
        }
    }

    for (const auto &actVal : root.value(QStringLiteral("onResponseReceivedActions")).toArray()) {
        const QJsonObject appendAction = actVal.toObject()
                                               .value(QStringLiteral("appendContinuationItemsAction"))
                                               .toObject();
        if (appendAction.isEmpty()) {
            continue;
        }
        HomeShelf contShelf;
        for (const auto &cVal : appendAction.value(QStringLiteral("continuationItems")).toArray()) {
            const QJsonObject cObj = cVal.toObject();
            const QJsonObject item = cObj.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject();
            if (!item.isEmpty()) {
                ShelfItem s = parseResponsiveListItem(item);
                if (!s.videoId.isEmpty()) {
                    TrackItem t = trackFromResponsiveListItem(item, albumFallback, trackArtistFallback);
                    applyDetailAlbumArt(t);
                    if (!t.setVideoId.isEmpty()) {
                        detail.isEditable = true;
                    }
                    if (t.isValid()) {
                        detail.tracks.append(std::move(t));
                    }
                } else if (!isLikedPlaylist && (!s.browseId.isEmpty() || !s.title.isEmpty())) {
                    contShelf.items.append(std::move(s));
                }
            } else if (cObj.contains(QStringLiteral("musicTwoRowItemRenderer"))) {
                if (!isLikedPlaylist) {
                    ShelfItem s = parseTwoRowItem(cObj.value(QStringLiteral("musicTwoRowItemRenderer")).toObject());
                    if (!s.browseId.isEmpty() || !s.videoId.isEmpty() || !s.title.isEmpty()) {
                        contShelf.items.append(std::move(s));
                    }
                }
            } else if (detail.continuation.isEmpty()) {
                const QString tok = extractContItemToken(cObj);
                if (!tok.isEmpty()) {
                    detail.continuation = tok;
                }
            }
        }
        if (!isLikedPlaylist && !contShelf.items.isEmpty()) {
            detail.shelves.append(std::move(contShelf));
        }
    }

    if (browseId == QStringLiteral("LM")
        || browseId == QStringLiteral("VLLM")) {
        for (auto &t : detail.tracks) {
            if (t.likeStatus == QStringLiteral("INDIFFERENT") || t.likeStatus.isEmpty()) {
                t.likeStatus = QStringLiteral("LIKE");
            }
        }
    }

    if (!detail.isAlbum && !detail.isPlaylist && !isLikedPlaylist) {
        deduplicateTracksPreferExplicit(detail.tracks);
    }
    if (!detail.isExplicit) {
        detail.isExplicit = std::any_of(detail.tracks.cbegin(), detail.tracks.cend(),
                                        [](const TrackItem &t) { return t.isExplicit; });
    }

    return detail;
}

NextQueueData InnertubeParser::parseNext(const QJsonObject &root)
{
    NextQueueData data;
    QJsonObject panel;

    if (root.contains(QStringLiteral("continuationContents"))) {
        panel = root.value(QStringLiteral("continuationContents"))
                    .toObject()
                    .value(QStringLiteral("playlistPanelContinuation"))
                    .toObject();
    } else {
        const QJsonObject watchNext = root.value(QStringLiteral("contents"))
                                          .toObject()
                                          .value(QStringLiteral("singleColumnMusicWatchNextResultsRenderer"))
                                          .toObject();
        const QJsonObject tabbed = watchNext.value(QStringLiteral("tabbedRenderer"))
                                       .toObject()
                                       .value(QStringLiteral("watchNextTabbedResultsRenderer"))
                                       .toObject();
        const QJsonArray tabs = tabbed.value(QStringLiteral("tabs")).toArray();

        for (int i = 0; i < tabs.size(); ++i) {
            const QJsonObject tab = tabs.at(i).toObject().value(QStringLiteral("tabRenderer")).toObject();
            const QString title = tab.value(QStringLiteral("title")).toString().toLower();
            const QString browseId = tab.value(QStringLiteral("endpoint"))
                                         .toObject()
                                         .value(QStringLiteral("browseEndpoint"))
                                         .toObject()
                                         .value(QStringLiteral("browseId"))
                                         .toString();
            if (title.contains(QStringLiteral("lyric")) || browseId.startsWith(QStringLiteral("MPLYt"))) {
                data.lyricsBrowseId = browseId;
            } else if (title.contains(QStringLiteral("related")) || browseId.startsWith(QStringLiteral("MPTRt"))) {
                data.relatedBrowseId = browseId;
            }
            if (panel.isEmpty()) {
                panel = tab.value(QStringLiteral("content"))
                            .toObject()
                            .value(QStringLiteral("musicQueueRenderer"))
                            .toObject()
                            .value(QStringLiteral("content"))
                            .toObject()
                            .value(QStringLiteral("playlistPanelRenderer"))
                            .toObject();
            }
        }
    }

    data.playlistId = panel.value(QStringLiteral("playlistId")).toString();
    data.continuation = extractContinuationFromArray(panel.value(QStringLiteral("continuations")).toArray());

    const QJsonArray contents = panel.value(QStringLiteral("contents")).toArray();
    auto captureCreditsBrowseId = [&data](const QJsonObject &panelRenderer) {
        const QString credId = extractCreditsBrowseId(panelRenderer);
        if (!credId.isEmpty()
            && (data.creditsBrowseId.isEmpty() || panelRenderer.value(QStringLiteral("selected")).toBool())) {
            data.creditsBrowseId = credId;
        }
    };

    for (const auto &val : contents) {
        const QJsonObject obj = val.toObject();
        if (obj.contains(QStringLiteral("playlistPanelVideoRenderer"))) {
            const QJsonObject pr = obj.value(QStringLiteral("playlistPanelVideoRenderer")).toObject();
            captureCreditsBrowseId(pr);
            TrackItem t = parsePlaylistPanelVideo(pr);
            if (t.isValid()) {
                data.tracks.append(std::move(t));
            }
        } else if (obj.contains(QStringLiteral("playlistPanelVideoWrapperRenderer"))) {
            const QJsonObject wrapper = obj.value(QStringLiteral("playlistPanelVideoWrapperRenderer")).toObject();
            QList<TrackItem> candidates;
            QList<QJsonObject> candidateRenderers;
            const QJsonObject primary = wrapper.value(QStringLiteral("primaryRenderer"))
                                            .toObject()
                                            .value(QStringLiteral("playlistPanelVideoRenderer"))
                                            .toObject();
            if (!primary.isEmpty()) {
                TrackItem pt = parsePlaylistPanelVideo(primary);
                if (pt.isValid()) {
                    candidates.append(std::move(pt));
                    candidateRenderers.append(primary);
                }
            }
            for (const auto &cpVal : wrapper.value(QStringLiteral("counterpart")).toArray()) {
                const QJsonObject cr = cpVal.toObject()
                                           .value(QStringLiteral("counterpartRenderer"))
                                           .toObject()
                                           .value(QStringLiteral("playlistPanelVideoRenderer"))
                                           .toObject();
                if (!cr.isEmpty()) {
                    TrackItem ct = parsePlaylistPanelVideo(cr);
                    if (ct.isValid()) {
                        candidates.append(std::move(ct));
                        candidateRenderers.append(cr);
                    }
                }
            }
            if (!candidates.isEmpty()) {
                auto scoreCandidate = [](const TrackItem &t) {
                    return (!t.isVideo ? 1000 : 0)
                           + (!InnertubeParser::isVideoThumbnailUrl(t.thumbnailUrl) ? 500 : 0)
                           + InnertubeParser::explicitAudioScore(t.isExplicit, t.isVideo) * 10;
                };
                int bestIdx = 0;
                int bestScore = scoreCandidate(candidates.at(0));
                for (int i = 1; i < candidates.size(); ++i) {
                    const int s = scoreCandidate(candidates.at(i));
                    if (s > bestScore) {
                        bestScore = s;
                        bestIdx = i;
                    }
                }
                captureCreditsBrowseId(candidateRenderers.at(bestIdx));
                if (data.creditsBrowseId.isEmpty()) {
                    for (const QJsonObject &candObj : candidateRenderers) {
                        captureCreditsBrowseId(candObj);
                    }
                }
                data.tracks.append(candidates.at(bestIdx));
            }
        } else if (obj.contains(QStringLiteral("automixPreviewVideoRenderer"))) {
            const QString autoPl = obj.value(QStringLiteral("automixPreviewVideoRenderer"))
                                       .toObject()
                                       .value(QStringLiteral("content"))
                                       .toObject()
                                       .value(QStringLiteral("automixPlaylistVideoRenderer"))
                                       .toObject()
                                       .value(QStringLiteral("navigationEndpoint"))
                                       .toObject()
                                       .value(QStringLiteral("watchPlaylistEndpoint"))
                                       .toObject()
                                       .value(QStringLiteral("playlistId"))
                                       .toString();
            if (!autoPl.isEmpty() && data.playlistId.isEmpty()) {
                data.playlistId = autoPl;
            }
        }
    }

    deduplicateTracksPreferExplicit(data.tracks);

    return data;
}

LyricsData InnertubeParser::parseLyrics(const QJsonObject &root)
{
    const QJsonObject sectionList = findSectionListRenderer(root);
    for (const auto &val : sectionList.value(QStringLiteral("contents")).toArray()) {
        const QJsonObject obj = val.toObject();
        if (obj.contains(QStringLiteral("timedLyricsRenderer"))) {
            const QJsonObject timed = obj.value(QStringLiteral("timedLyricsRenderer")).toObject();
            LyricsData data;
            data.synced = true;
            data.source = extractRunText(timed.value(QStringLiteral("footerLabel")).toObject());
            if (data.source.isEmpty()) {
                data.source = QStringLiteral("YouTube Music");
            }
            for (const auto &lineVal : timed.value(QStringLiteral("timedLyricsData")).toArray()) {
                const QJsonObject lineObj = lineVal.toObject();
                const int startMs = lineObj.value(QStringLiteral("cueRange"))
                                        .toObject()
                                        .value(QStringLiteral("startTimeMilliseconds"))
                                        .toString()
                                        .toInt();
                const QString text = lineObj.value(QStringLiteral("lyricLine")).toString();
                data.lines.append(LyricLine{startMs, text});
            }
            if (!data.lines.isEmpty()) {
                return data;
            }
        } else if (obj.contains(QStringLiteral("musicDescriptionShelfRenderer"))) {
            const QJsonObject desc = obj.value(QStringLiteral("musicDescriptionShelfRenderer")).toObject();
            const QString text = extractRunText(desc.value(QStringLiteral("description")).toObject());
            const QString footer = extractRunText(desc.value(QStringLiteral("footer")).toObject());
            return LyricsParser::parsePlain(text, footer.isEmpty() ? QStringLiteral("YouTube Music") : footer);
        }
    }
    return LyricsData{};
}

CreditsData InnertubeParser::parseCredits(const QJsonObject &root)
{
    CreditsData credits;
    const QJsonArray actions = root.value(QStringLiteral("onResponseReceivedActions")).toArray();
    for (const auto &actVal : actions) {
        const QJsonObject popup = actVal.toObject()
                                      .value(QStringLiteral("openPopupAction"))
                                      .toObject()
                                      .value(QStringLiteral("popup"))
                                      .toObject();
        const QJsonObject dlg = popup.value(QStringLiteral("dismissableDialogRenderer")).toObject();
        if (!dlg.isEmpty()) {
            const QJsonObject meta = dlg.value(QStringLiteral("metadata"))
                                         .toObject()
                                         .value(QStringLiteral("musicMultiRowListItemRenderer"))
                                         .toObject();
            QString metaTitle = extractRunText(meta.value(QStringLiteral("title")).toObject()).trimmed();
            if (metaTitle.isEmpty()) {
                metaTitle = dlg.value(QStringLiteral("title")).toString().trimmed();
            }
            credits.title = metaTitle;

            for (const auto &secVal : dlg.value(QStringLiteral("sections")).toArray()) {
                const QJsonObject sec = secVal.toObject()
                                            .value(QStringLiteral("dismissableDialogContentSectionRenderer"))
                                            .toObject();
                if (sec.isEmpty()) {
                    continue;
                }
                const QString role = normalizeCreditRoleName(extractRunText(sec.value(QStringLiteral("title")).toObject()));
                const QString val = extractRunText(sec.value(QStringLiteral("subtitle")).toObject());
                addMergedCredit(credits.entries, role, val);
            }

            const QString secondTitle = extractRunText(meta.value(QStringLiteral("secondTitle")).toObject()).trimmed();
            if (!secondTitle.isEmpty()) {
                static const QRegularExpression yearRe(QStringLiteral(R"(\b((?:19|20)\d{2})\b)"));
                const auto ym = yearRe.match(secondTitle);
                if (ym.hasMatch()) {
                    const bool hasRelease = std::any_of(credits.entries.cbegin(), credits.entries.cend(),
                                                        [](const TrackCredit &c) {
                                                            return c.role.contains(QStringLiteral("release"), Qt::CaseInsensitive)
                                                                   || c.role.contains(QStringLiteral("year"), Qt::CaseInsensitive);
                                                        });
                    if (!hasRelease) {
                        addMergedCredit(credits.entries, QStringLiteral("Release Date"), ym.captured(1));
                    }
                }
            }

            if (!credits.entries.isEmpty()) {
                credits.source = QStringLiteral("YouTube Music Credits");
                return credits;
            }
        }

        const QJsonObject confirmDlg = popup.value(QStringLiteral("confirmDialogRenderer")).toObject();
        if (!confirmDlg.isEmpty()) {
            QStringList lines;
            for (const auto &msgVal : confirmDlg.value(QStringLiteral("dialogMessages")).toArray()) {
                const QString line = extractRunText(msgVal.toObject()).trimmed();
                if (!line.isEmpty()) {
                    lines.append(line);
                }
            }
            if (!lines.isEmpty()) {
                credits = parseTopicDescriptionCredits(lines.join(QLatin1Char('\n')),
                                                       extractRunText(confirmDlg.value(QStringLiteral("title")).toObject()));
                if (!credits.isEmpty()) {
                    credits.source = QStringLiteral("YouTube Music Credits");
                    return credits;
                }
            }
        }
    }

    const QJsonObject sectionList = findSectionListRenderer(root);
    for (const auto &val : sectionList.value(QStringLiteral("contents")).toArray()) {
        const QJsonObject desc = val.toObject().value(QStringLiteral("musicDescriptionShelfRenderer")).toObject();
        if (!desc.isEmpty()) {
            const QString header = extractRunText(desc.value(QStringLiteral("header")).toObject()).trimmed();
            const QString text = extractRunText(desc.value(QStringLiteral("description")).toObject()).trimmed();
            if (!text.isEmpty()) {
                credits = parseTopicDescriptionCredits(text, header);
                if (credits.isEmpty() && !header.isEmpty()) {
                    addMergedCredit(credits.entries, header, text);
                }
                if (!credits.isEmpty()) {
                    credits.source = QStringLiteral("YouTube Music Credits");
                    return credits;
                }
            }
        }
    }

    return credits;
}

CreditsData InnertubeParser::parseTopicDescriptionCredits(const QString &description,
                                                          const QString &title,
                                                          const QString &artist,
                                                          const QString &album,
                                                          const QString &uploader,
                                                          const QString &releaseDate)
{
    CreditsData credits;
    credits.title = title.trimmed();
    bool foundTopicStructure = false;

    static const QSet<QString> kKnownRoles{
        QStringLiteral("associated performer"),
        QStringLiteral("main artist"),
        QStringLiteral("featured artist"),
        QStringLiteral("performer"),
        QStringLiteral("performed by"),
        QStringLiteral("vocals"),
        QStringLiteral("vocalist"),
        QStringLiteral("producer"),
        QStringLiteral("produced by"),
        QStringLiteral("executive producer"),
        QStringLiteral("co-producer"),
        QStringLiteral("composer"),
        QStringLiteral("lyricist"),
        QStringLiteral("writer"),
        QStringLiteral("songwriter"),
        QStringLiteral("written by"),
        QStringLiteral("author"),
        QStringLiteral("arranger"),
        QStringLiteral("mixer"),
        QStringLiteral("mixing engineer"),
        QStringLiteral("mastering engineer"),
        QStringLiteral("recording engineer"),
        QStringLiteral("engineer"),
        QStringLiteral("studio personnel"),
        QStringLiteral("music publisher"),
        QStringLiteral("publisher"),
        QStringLiteral("label"),
        QStringLiteral("released on"),
        QStringLiteral("release date"),
    };

    static const QRegularExpression roleLineRe(QStringLiteral(R"(^([A-Za-z][A-Za-z0-9 &/\-]{1,36}):\s*(.+)$)"));
    static const QString kProvidedPrefix = QStringLiteral("Provided to YouTube by ");

    const QStringList lines = description.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()
            || line.compare(QStringLiteral("Auto-generated by YouTube."), Qt::CaseInsensitive) == 0) {
            continue;
        }
        if (line.startsWith(kProvidedPrefix, Qt::CaseInsensitive)) {
            const QString label = line.mid(kProvidedPrefix.size()).trimmed();
            if (!label.isEmpty()) {
                addMergedCredit(credits.entries, QStringLiteral("Source / Label"), label);
                foundTopicStructure = true;
            }
            continue;
        }
        const auto m = roleLineRe.match(line);
        if (m.hasMatch()) {
            const QString key = m.captured(1).trimmed().toLower();
            if (kKnownRoles.contains(key)) {
                addMergedCredit(credits.entries, normalizeCreditRoleName(m.captured(1)), m.captured(2));
                foundTopicStructure = true;
            }
        }
    }

    auto hasRole = [&credits](const QString &targetRole) {
        return std::any_of(credits.entries.cbegin(), credits.entries.cend(),
                           [&targetRole](const TrackCredit &c) {
                               return c.role.compare(targetRole, Qt::CaseInsensitive) == 0;
                           });
    };

    if (!artist.trimmed().isEmpty() && !hasRole(QStringLiteral("Performed by"))) {
        addMergedCredit(credits.entries, QStringLiteral("Performed by"), artist);
    }
    if (!album.trimmed().isEmpty() && !hasRole(QStringLiteral("Album"))) {
        addMergedCredit(credits.entries, QStringLiteral("Album"), album);
    }
    if (!releaseDate.trimmed().isEmpty() && !hasRole(QStringLiteral("Release Date"))) {
        addMergedCredit(credits.entries, QStringLiteral("Release Date"), releaseDate);
    }

    QString cleanUploader = uploader.trimmed();
    static const QRegularExpression topicRe(QStringLiteral(R"(\s*[-–—]\s*Topic$)"),
                                            QRegularExpression::CaseInsensitiveOption);
    cleanUploader.remove(topicRe);
    cleanUploader = cleanUploader.trimmed();
    if (!cleanUploader.isEmpty() && !hasRole(QStringLiteral("Source / Label"))
        && cleanUploader.compare(artist.trimmed(), Qt::CaseInsensitive) != 0) {
        addMergedCredit(credits.entries, QStringLiteral("Channel"), cleanUploader);
    }

    if (foundTopicStructure) {
        credits.source = QStringLiteral("YouTube Topic Credits");
    } else if (!credits.entries.isEmpty()) {
        credits.source = QStringLiteral("Track Metadata");
    }
    return credits;
}

QList<TrackItem> InnertubeParser::parseQueueMetadata(const QJsonObject &root)
{
    QList<TrackItem> out;
    const QJsonArray queueDatas = root.value(QStringLiteral("queueDatas")).toArray();
    for (const auto &val : queueDatas) {
        const QJsonObject content = val.toObject().value(QStringLiteral("content")).toObject();
        QJsonObject panel;
        if (content.contains(QStringLiteral("playlistPanelVideoRenderer"))) {
            panel = content.value(QStringLiteral("playlistPanelVideoRenderer")).toObject();
        } else if (content.contains(QStringLiteral("playlistPanelVideoWrapperRenderer"))) {
            panel = content.value(QStringLiteral("playlistPanelVideoWrapperRenderer"))
                        .toObject()
                        .value(QStringLiteral("primaryRenderer"))
                        .toObject()
                        .value(QStringLiteral("playlistPanelVideoRenderer"))
                        .toObject();
        }
        if (panel.isEmpty()) {
            continue;
        }
        TrackItem t = parsePlaylistPanelVideo(panel);
        if (t.isValid()) {
            out.append(std::move(t));
        }
    }
    return out;
}

} // namespace KytMusic
