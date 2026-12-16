#pragma once

#include "YtmTypes.h"

#include <QJsonArray>
#include <QList>
#include <QString>

namespace KytMusic {

class LyricsParser
{
public:
    static LyricsData parseLrc(const QString &lrcText, const QString &source = QStringLiteral("LRCLIB"));
    static LyricsData parsePlain(const QString &plainText, const QString &source = QStringLiteral("YouTube Music"));
    static int activeLineIndex(const QList<LyricLine> &lines, int positionMs);

    static QString normalizeTrackTitle(const QString &rawTitle);
    static QString normalizeArtistName(const QString &rawArtist);
    static QList<LyricsCandidate> rankLrcLibResults(const QJsonArray &candidates,
                                                    const QString &targetTitle,
                                                    const QString &targetArtist,
                                                    int targetDurationSeconds);
    static LyricsData selectBestLrcLibResult(const QJsonArray &candidates,
                                             const QString &targetTitle,
                                             const QString &targetArtist,
                                             int targetDurationSeconds);
};

} // namespace KytMusic
