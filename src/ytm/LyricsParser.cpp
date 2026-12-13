#include "LyricsParser.h"

#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <limits>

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

LyricsData LyricsParser::selectBestLrcLibResult(const QJsonArray &candidates,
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
    };

    QJsonObject winner;
    int winningScore = std::numeric_limits<int>::min();
    for (const auto &val : candidates) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        if (obj.value(QStringLiteral("instrumental")).toBool()) {
            continue;
        }
        const QString synced = obj.value(QStringLiteral("syncedLyrics")).toString().trimmed();
        const QString plain = obj.value(QStringLiteral("plainLyrics")).toString().trimmed();
        if (synced.isEmpty() && plain.isEmpty()) {
            continue;
        }

        const QString candTitle = obj.value(QStringLiteral("trackName")).toString();
        const QString candArtist = obj.value(QStringLiteral("artistName")).toString();
        const QString candAlbum = obj.value(QStringLiteral("albumName")).toString();
        const QString candTitleKey = normalizeComparisonKey(normalizeTrackTitle(candTitle));
        const QString candArtistKey = normalizeComparisonKey(normalizeArtistName(candArtist));
        const QString candRawArtistKey = normalizeComparisonKey(candArtist);

        int score = 0;
        bool titleMatched = false;
        bool artistMatched = false;

        if (!synced.isEmpty()) {
            score += 500;
        }

        if (!targetTitleKey.isEmpty() && !candTitleKey.isEmpty()) {
            if (candTitleKey == targetTitleKey) {
                score += 200;
                titleMatched = true;
            } else if (candTitleKey.contains(targetTitleKey) || targetTitleKey.contains(candTitleKey)) {
                score += 80;
                titleMatched = true;
            } else {
                score -= 250;
            }
        }

        if (!targetArtistKey.isEmpty() && (!candArtistKey.isEmpty() || !candRawArtistKey.isEmpty())) {
            if (candArtistKey == targetArtistKey || candRawArtistKey == targetArtistKey) {
                score += 180;
                artistMatched = true;
            } else if (candRawArtistKey.contains(targetArtistKey) || targetArtistKey.contains(candArtistKey)) {
                score += 110;
                artistMatched = true;
            } else {
                score -= 200;
            }
        } else if (targetArtistKey.isEmpty()) {
            artistMatched = true;
        }

        if (!titleMatched && !artistMatched) {
            continue;
        }

        for (const QString &tok : kVariantTokens) {
            const bool inTarget = containsVariantToken(targetTitle, tok);
            const bool inCand = containsVariantToken(candTitle, tok) || containsVariantToken(candAlbum, tok);
            if (!inTarget && inCand) {
                score -= 180;
                break;
            }
        }

        const double candDur = obj.value(QStringLiteral("duration")).toDouble(0.0);
        if (targetDurationSeconds > 0 && candDur > 0.0) {
            const double diff = std::abs(candDur - static_cast<double>(targetDurationSeconds));
            if (diff <= 2.0) {
                score += 140;
            } else if (diff <= 5.0) {
                score += 100;
            } else if (diff <= 10.0) {
                score += 60;
            } else if (diff <= 20.0) {
                score += 10;
            } else {
                score -= qMin(220, static_cast<int>((diff - 20.0) * 4.0));
            }
        }

        if (score > 0 && score > winningScore) {
            winningScore = score;
            winner = obj;
        }
    }

    if (winner.isEmpty()) {
        return LyricsData{};
    }

    const QString winSynced = winner.value(QStringLiteral("syncedLyrics")).toString().trimmed();
    if (!winSynced.isEmpty()) {
        LyricsData parsed = parseLrc(winSynced, QStringLiteral("LRCLIB (Synced)"));
        if (parsed.synced && !parsed.lines.isEmpty()) {
            return parsed;
        }
    }

    const QString winPlain = winner.value(QStringLiteral("plainLyrics")).toString().trimmed();
    if (!winPlain.isEmpty()) {
        return parsePlain(winPlain, QStringLiteral("LRCLIB"));
    }

    return LyricsData{};
}

} // namespace KytMusic
