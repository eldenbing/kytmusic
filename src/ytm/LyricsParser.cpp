#include "LyricsParser.h"

#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace KytMusic {

namespace {

QString collapseWhitespace(const QString &text)
{
    static const QRegularExpression multiSpaceRe(QStringLiteral(R"(\s{2,})"));
    QString out = text;
    out.replace(multiSpaceRe, QStringLiteral(" "));
    return out.trimmed();
}

QString normalizeComparisonKey(const QString &text)
{
    static const QRegularExpression nonAlnumRe(QStringLiteral(R"([^\p{L}\p{N}\s])"));
    QString s = text.toLower();
    s.replace(nonAlnumRe, QStringLiteral(" "));
    return collapseWhitespace(s);
}

bool containsVariantToken(const QString &text, const QString &token)
{
    const QString hay = QLatin1Char(' ') + normalizeComparisonKey(text) + QLatin1Char(' ');
    const QString needle = QLatin1Char(' ') + token + QLatin1Char(' ');
    return hay.contains(needle);
}

struct ArtistMatchResult {
    bool matched = false;
    bool exactOrDirect = false;
};

QStringList splitArtistTokens(const QString &rawArtist)
{
    static const QRegularExpression splitRe(
        QStringLiteral(R"(\s*(?:,|&|;|/|\bfeat\.?\b|\bft\.?\b|\bfeaturing\b|\bx\b|\band\b)\s*)"),
        QRegularExpression::CaseInsensitiveOption);
    const QStringList parts = rawArtist.split(splitRe, Qt::SkipEmptyParts);
    QStringList out;
    for (const QString &part : parts) {
        const QString key = normalizeComparisonKey(part);
        if (key.size() >= 3 && !out.contains(key)) {
            out.append(key);
        }
    }
    return out;
}

bool containsWordKey(const QString &hayKey, const QString &needleKey)
{
    if (hayKey.isEmpty() || needleKey.isEmpty()) {
        return false;
    }
    if (hayKey == needleKey) {
        return true;
    }
    const QString hay = QLatin1Char(' ') + hayKey + QLatin1Char(' ');
    const QString needle = QLatin1Char(' ') + needleKey + QLatin1Char(' ');
    return hay.contains(needle);
}

ArtistMatchResult artistMatchesMetadata(const QString &targetArtist,
                                        const QString &candArtist,
                                        const QString &candTitle,
                                        const QString &candAlbum)
{
    const QString targetPrimaryKey = normalizeComparisonKey(LyricsParser::normalizeArtistName(targetArtist));
    const QString targetRawKey = normalizeComparisonKey(targetArtist);
    if (targetPrimaryKey.isEmpty() && targetRawKey.isEmpty()) {
        return {true, true};
    }

    const QString candArtistKey = normalizeComparisonKey(LyricsParser::normalizeArtistName(candArtist));
    const QString candRawArtistKey = normalizeComparisonKey(candArtist);
    const QString candTitleKey = normalizeComparisonKey(candTitle);
    const QString candAlbumKey = normalizeComparisonKey(candAlbum);

    if ((!targetPrimaryKey.isEmpty() && (candArtistKey == targetPrimaryKey || candRawArtistKey == targetPrimaryKey))
        || (!targetRawKey.isEmpty() && (candRawArtistKey == targetRawKey || candArtistKey == targetRawKey))) {
        return {true, true};
    }

    if (!targetPrimaryKey.isEmpty()
        && (containsWordKey(candRawArtistKey, targetPrimaryKey)
            || containsWordKey(targetPrimaryKey, candArtistKey))) {
        return {true, true};
    }

    const QStringList targetTokens = splitArtistTokens(targetArtist);
    for (const QString &tok : targetTokens) {
        if (containsWordKey(candRawArtistKey, tok) || containsWordKey(candArtistKey, tok)) {
            return {true, true};
        }
    }

    if (!targetPrimaryKey.isEmpty()
        && (containsWordKey(candTitleKey, targetPrimaryKey) || containsWordKey(candAlbumKey, targetPrimaryKey))) {
        return {true, false};
    }
    for (const QString &tok : targetTokens) {
        if (tok.size() >= 4 && (containsWordKey(candTitleKey, tok) || containsWordKey(candAlbumKey, tok))) {
            return {true, false};
        }
    }

    return {false, false};
}

bool isNonLatinScriptChar(QChar ch)
{
    const QChar::Script script = ch.script();
    switch (script) {
    case QChar::Script_Common:
    case QChar::Script_Inherited:
    case QChar::Script_Unknown:
    case QChar::Script_Latin:
        return false;
    default:
        return true;
    }
}

bool isPureAsciiText(const QString &text)
{
    for (QChar ch : text) {
        if (ch.unicode() > 127) {
            return false;
        }
    }
    return true;
}

bool hasNonLatinScript(const QString &text)
{
    for (QChar ch : text) {
        if (isNonLatinScriptChar(ch)) {
            return true;
        }
    }
    return false;
}

bool hasScriptOrLanguageMismatch(const QString &targetTitle,
                                 const QString &targetArtist,
                                 const QString &candTitle,
                                 const QString &candArtist,
                                 const QString &lyricsSample)
{
    const QString targetCombined = targetTitle + QLatin1Char(' ') + targetArtist;
    const bool targetHasNonLatin = hasNonLatinScript(targetCombined);
    const bool targetIsAscii = isPureAsciiText(targetCombined);

    const QString candMeta = candTitle + QLatin1Char(' ') + candArtist;
    if (!targetHasNonLatin && (hasNonLatinScript(candMeta) || hasNonLatinScript(lyricsSample))) {
        return true;
    }

    if (targetIsAscii && !lyricsSample.isEmpty()) {
        if (lyricsSample.contains(QChar(0x00BF)) /* ¿ */
            || lyricsSample.contains(QChar(0x00A1)) /* ¡ */) {
            return true;
        }
        int letterCount = 0;
        int nonAsciiLetterCount = 0;
        for (QChar ch : lyricsSample) {
            if (ch.isLetter()) {
                ++letterCount;
                if (ch.unicode() > 127) {
                    ++nonAsciiLetterCount;
                }
            }
        }
        if (letterCount >= 20 && nonAsciiLetterCount * 100 >= letterCount * 5) {
            return true;
        }
    }

    return false;
}

} // namespace

LyricsData LyricsParser::parseLrc(const QString &lrcText, const QString &source)
{
    LyricsData result;
    result.source = source;
    result.synced = true;

    static const QRegularExpression offsetRe(QStringLiteral(R"(^\s*\[offset:\s*([+-]?\d+)\s*\]\s*$)"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression timestampRe(QStringLiteral(R"(\[(\d{1,3}):(\d{1,2})(?:[.:](\d{1,3}))?\])"));
    static const QRegularExpression metadataTagRe(QStringLiteral(R"(^\s*\[[a-zA-Z]+:.*\]\s*$)"));

    int offsetMs = 0;
    const QStringList rawLines = lrcText.split(QLatin1Char('\n'));
    QList<LyricLine> parsed;

    for (const QString &rawLine : rawLines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }

        const auto offsetMatch = offsetRe.match(line);
        if (offsetMatch.hasMatch()) {
            offsetMs = offsetMatch.captured(1).toInt();
            continue;
        }

        auto it = timestampRe.globalMatch(line);
        QList<int> timestamps;
        int lastTagEnd = 0;

        while (it.hasNext()) {
            const auto match = it.next();
            const int minutes = match.captured(1).toInt();
            const int seconds = match.captured(2).toInt();
            int millis = 0;
            const QString frac = match.captured(3);
            if (!frac.isEmpty()) {
                if (frac.size() == 1) {
                    millis = frac.toInt() * 100;
                } else if (frac.size() == 2) {
                    millis = frac.toInt() * 10;
                } else {
                    millis = frac.left(3).toInt();
                }
            }
            const int totalMs = std::max(0, (minutes * 60 + seconds) * 1000 + millis + offsetMs);
            timestamps.append(totalMs);
            lastTagEnd = match.capturedEnd();
        }

        if (timestamps.isEmpty()) {
            if (metadataTagRe.match(line).hasMatch()) {
                continue;
            }
            continue;
        }

        const QString lyricText = line.mid(lastTagEnd).trimmed();
        for (int ts : timestamps) {
            parsed.append(LyricLine{ts, lyricText});
        }
    }

    if (parsed.isEmpty()) {
        return parsePlain(lrcText, source);
    }

    std::stable_sort(parsed.begin(), parsed.end(), [](const LyricLine &a, const LyricLine &b) {
        return a.timeMs < b.timeMs;
    });

    result.lines = std::move(parsed);
    return result;
}

LyricsData LyricsParser::parsePlain(const QString &plainText, const QString &source)
{
    LyricsData result;
    result.synced = false;
    result.source = source;

    const QStringList lines = plainText.split(QLatin1Char('\n'));
    result.lines.reserve(lines.size());
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty() || (!result.lines.isEmpty() && !result.lines.last().text.isEmpty())) {
            result.lines.append(LyricLine{-1, trimmed});
        }
    }
    return result;
}

int LyricsParser::activeLineIndex(const QList<LyricLine> &lines, int positionMs)
{
    if (lines.isEmpty() || positionMs < 0) {
        return -1;
    }

    // Unsynced lyrics have negative timestamps.
    if (lines.first().timeMs < 0) {
        return -1;
    }

    auto upper = std::upper_bound(lines.cbegin(), lines.cend(), positionMs,
                                  [](int pos, const LyricLine &line) {
                                      return pos < line.timeMs;
                                  });
    if (upper == lines.cbegin()) {
        return -1;
    }
    return static_cast<int>(std::distance(lines.cbegin(), std::prev(upper)));
}

QString LyricsParser::normalizeTrackTitle(const QString &rawTitle)
{
    const QString trimmed = rawTitle.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }

    static const QRegularExpression squareBracketRe(QStringLiteral(R"(\s*\[[^\]]*\])"));
    static const QRegularExpression noiseParenRe(QStringLiteral(
        R"(\s*\((?:official(?:\s+(?:music\s+|lyric\s+)?(?:audio|video|visualizer))?|music\s+video|lyric\s+video|lyrics?|audio(?:\s+only)?|video|visualizer|with\s+lyrics|full\s+song|explicit(?:\s+(?:version|edition))?|clean(?:\s+(?:version|edition))?|edited(?:\s+(?:version|edition))?|album\s+(?:version|edit)|radio\s+(?:edit|version)|single\s+(?:version|edit)|original\s+(?:mix|version)|hd|hq|4k|(?:(?:\d{4}\s+)?remaster(?:ed)?(?:\s+\d{4})?)|(?:deluxe(?:\s+(?:edition|version))?)|bonus\s+track|(?:feat\.?|ft\.?|featuring|with)\s+[^)]*)\))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression trailingFeatRe(
        QStringLiteral(R"(\s+(?:feat\.?|ft\.?|featuring)\s+.*$)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression trailingDashNoiseRe(QStringLiteral(
        R"(\s+[-–—]\s*(?:official(?:\s+(?:music\s+|lyric\s+)?(?:audio|video|visualizer))?|lyrics?|audio(?:\s+only)?|video|visualizer|explicit(?:\s+(?:version|edition))?|clean(?:\s+(?:version|edition))?|edited(?:\s+(?:version|edition))?|topic|(?:\d{4}\s+)?remaster(?:ed)?(?:\s+\d{4})?)\s*$)"),
        QRegularExpression::CaseInsensitiveOption);

    QString out = trimmed;
    out.replace(squareBracketRe, QString());
    out.replace(noiseParenRe, QString());
    out.replace(trailingDashNoiseRe, QString());
    out.replace(trailingFeatRe, QString());
    out = collapseWhitespace(out);

    return out.isEmpty() ? trimmed : out;
}

QString LyricsParser::normalizeArtistName(const QString &rawArtist)
{
    const QString trimmed = rawArtist.trimmed();
    if (trimmed.isEmpty()) {
        return QString();
    }

    static const QRegularExpression topicRe(
        QStringLiteral(R"(\s*[-–—]\s*Topic\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression officialChannelRe(
        QStringLiteral(R"(\s*(?:[-–—]\s*)?Official(?:\s+Channel)?\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression vevoRe(
        QStringLiteral(R"(VEVO\s*$)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression camelBoundaryRe(
        QStringLiteral(R"((\p{Ll})(\p{Lu}))"));
    static const QRegularExpression parenFeatRe(
        QStringLiteral(R"(\s*\((?:feat\.?|ft\.?|featuring|with)\s+[^)]*\))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression trailingFeatRe(
        QStringLiteral(R"(\s+(?:feat\.?|ft\.?|featuring)\s+.*$)"),
        QRegularExpression::CaseInsensitiveOption);

    QString out = trimmed;
    const int bulletIdx = out.indexOf(QStringLiteral(" • "));
    if (bulletIdx > 0) {
        out = out.left(bulletIdx);
    }
    out.replace(topicRe, QString());
    out.replace(officialChannelRe, QString());
    const bool hadVevo = vevoRe.match(out).hasMatch();
    if (hadVevo) {
        out.replace(vevoRe, QString());
        if (!out.contains(QLatin1Char(' '))) {
            out.replace(camelBoundaryRe, QStringLiteral("\\1 \\2"));
        }
    }
    out.replace(parenFeatRe, QString());
    out.replace(trailingFeatRe, QString());

    const int commaIdx = out.indexOf(QStringLiteral(", "));
    if (commaIdx > 0) {
        const QString after = out.mid(commaIdx + 2).trimmed().toLower();
        if (!after.startsWith(QStringLiteral("the "))
            && !after.startsWith(QStringLiteral("inc"))
            && !after.startsWith(QStringLiteral("jr"))
            && !after.startsWith(QStringLiteral("sr"))) {
            out = out.left(commaIdx);
        }
    }

    out = collapseWhitespace(out);
    return out.isEmpty() ? trimmed : out;
}

QList<LyricsCandidate> LyricsParser::rankLrcLibResults(const QJsonArray &candidates,
                                                       const QString &targetTitle,
                                                       const QString &targetArtist,
                                                       int targetDurationSeconds)
{
    const QString targetTitleClean = normalizeTrackTitle(targetTitle);
    const QString targetArtistClean = normalizeArtistName(targetArtist);
    const QString targetTitleKey = normalizeComparisonKey(targetTitleClean);
    const QString targetArtistKey = normalizeComparisonKey(targetArtistClean);

    static const QStringList kVariantTokens = {
        QStringLiteral("remix"),
        QStringLiteral("slowed"),
        QStringLiteral("sped up"),
        QStringLiteral("speed up"),
        QStringLiteral("nightcore"),
        QStringLiteral("live"),
        QStringLiteral("acoustic"),
        QStringLiteral("karaoke"),
        QStringLiteral("instrumental"),
        QStringLiteral("cover"),
        QStringLiteral("reverb"),
        QStringLiteral("8d"),
        QStringLiteral("tv size"),
        QStringLiteral("short"),
        QStringLiteral("opening"),
        QStringLiteral("game edit"),
        QStringLiteral("movie"),
    };

    QList<LyricsCandidate> ranked;
    QSet<qint64> seenIds;

    for (const auto &val : candidates) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        if (obj.value(QStringLiteral("instrumental")).toBool()) {
            continue;
        }
        const QString syncedText = obj.value(QStringLiteral("syncedLyrics")).toString().trimmed();
        const QString plainText = obj.value(QStringLiteral("plainLyrics")).toString().trimmed();
        if (syncedText.isEmpty() && plainText.isEmpty()) {
            continue;
        }

        const qint64 candId = static_cast<qint64>(obj.value(QStringLiteral("id")).toDouble(0.0));
        if (candId > 0) {
            if (seenIds.contains(candId)) {
                continue;
            }
            seenIds.insert(candId);
        }

        LyricsData parsed;
        if (!syncedText.isEmpty()) {
            parsed = parseLrc(syncedText, QStringLiteral("LRCLIB (Synced)"));
        }
        if (parsed.lines.isEmpty() && !plainText.isEmpty()) {
            parsed = parsePlain(plainText, QStringLiteral("LRCLIB"));
        }
        if (parsed.lines.isEmpty()) {
            continue;
        }

        const QString candTitle = obj.value(QStringLiteral("trackName")).toString();
        const QString candArtist = obj.value(QStringLiteral("artistName")).toString();
        const QString candAlbum = obj.value(QStringLiteral("albumName")).toString();
        const QString candTitleKey = normalizeComparisonKey(normalizeTrackTitle(candTitle));

        int score = 0;
        bool titleMatched = false;
        bool artistMatched = false;

        if (parsed.synced) {
            score += 450;
        }

        if (!targetTitleKey.isEmpty() && !candTitleKey.isEmpty()) {
            if (candTitleKey == targetTitleKey) {
                score += 220;
                titleMatched = true;
            } else if (candTitleKey.contains(targetTitleKey) || targetTitleKey.contains(candTitleKey)) {
                score += 90;
                titleMatched = true;
            } else {
                score -= 260;
            }
        }

        if (!targetArtistKey.isEmpty()) {
            const ArtistMatchResult match = artistMatchesMetadata(targetArtist, candArtist, candTitle, candAlbum);
            artistMatched = match.matched;
            if (match.matched) {
                score += match.exactOrDirect ? 180 : 60;
            } else {
                score -= 1050;
                const QString lyricsSample = (syncedText.isEmpty() ? plainText : syncedText).left(600);
                if (hasScriptOrLanguageMismatch(targetTitle, targetArtist, candTitle, candArtist, lyricsSample)) {
                    score -= 300;
                }
            }
        } else {
            artistMatched = true;
        }

        if (!titleMatched && !artistMatched) {
            continue;
        }

        for (const QString &tok : kVariantTokens) {
            const bool inTarget = containsVariantToken(targetTitle, tok);
            const bool inCand = containsVariantToken(candTitle, tok) || containsVariantToken(candAlbum, tok);
            if (!inTarget && inCand) {
                score -= 260;
                break;
            }
        }

        const double candDur = obj.value(QStringLiteral("duration")).toDouble(0.0);
        if (targetDurationSeconds > 0 && candDur > 0.0) {
            const double diff = std::abs(candDur - static_cast<double>(targetDurationSeconds));
            if (diff <= 2.0) {
                score += 160;
            } else if (diff <= 5.0) {
                score += 120;
            } else if (diff <= 10.0) {
                score += 70;
            } else if (diff <= 15.0) {
                score += 20;
            } else if (diff <= 30.0) {
                score -= qRound((diff - 15.0) * 10.0);
            } else {
                score -= qMin(750, 150 + qRound((diff - 30.0) * 14.0));
            }
        }

        if (parsed.synced) {
            int nonEmptyCount = 0;
            int prevTs = -1;
            int maxGapMs = 0;
            int lastTs = 0;
            for (const auto &line : std::as_const(parsed.lines)) {
                if (line.timeMs < 0) {
                    continue;
                }
                lastTs = qMax(lastTs, line.timeMs);
                if (!line.text.trimmed().isEmpty()) {
                    ++nonEmptyCount;
                    if (prevTs >= 0) {
                        maxGapMs = qMax(maxGapMs, line.timeMs - prevTs);
                    }
                    prevTs = line.timeMs;
                }
            }

            score += qMin(140, nonEmptyCount * 3);
            if (nonEmptyCount < 5) {
                score -= 140;
            }
            if (maxGapMs >= 90000) {
                score -= 220;
            } else if (maxGapMs >= 60000) {
                score -= 120;
            }
            if (targetDurationSeconds > 30 && lastTs > 0) {
                const double coverage = static_cast<double>(lastTs) / static_cast<double>(targetDurationSeconds * 1000);
                if (coverage < 0.45) {
                    score -= 180;
                } else if (coverage >= 0.70) {
                    score += 60;
                }
            }
        } else {
            int nonEmptyCount = 0;
            for (const auto &line : std::as_const(parsed.lines)) {
                if (!line.text.trimmed().isEmpty()) {
                    ++nonEmptyCount;
                }
            }
            score += qMin(60, nonEmptyCount);
        }

        LyricsCandidate cand;
        cand.id = candId;
        cand.trackName = candTitle.trimmed();
        cand.artistName = candArtist.trimmed();
        cand.albumName = candAlbum.trimmed();
        cand.durationSeconds = (candDur > 0.0) ? qRound(candDur) : 0;
        cand.synced = parsed.synced;
        cand.artistMatched = artistMatched;
        cand.source = parsed.source;
        cand.score = score;
        cand.data = std::move(parsed);
        ranked.append(std::move(cand));
    }

    std::stable_sort(ranked.begin(), ranked.end(), [](const LyricsCandidate &a, const LyricsCandidate &b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        if (a.synced != b.synced) {
            return a.synced;
        }
        return a.data.lines.size() > b.data.lines.size();
    });

    return ranked;
}

LyricsData LyricsParser::selectBestLrcLibResult(const QJsonArray &candidates,
                                                const QString &targetTitle,
                                                const QString &targetArtist,
                                                int targetDurationSeconds)
{
    const QList<LyricsCandidate> ranked = rankLrcLibResults(
        candidates, targetTitle, targetArtist, targetDurationSeconds);
    for (const auto &cand : ranked) {
        if (cand.artistMatched && cand.score > 0) {
            return cand.data;
        }
    }
    return LyricsData{};
}

} // namespace KytMusic
