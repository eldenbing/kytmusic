#include "DiscoveryHelper.h"

#include "InnertubeParser.h"
#include "LyricsParser.h"

#include <QRandomGenerator>

#include <array>

namespace KytMusic::DiscoveryHelper {

namespace {

constexpr std::array<const char *, 52> kGenres = {
    "indie rock",       "jazz fusion",     "bossa nova",      "funk soul",
    "synthpop",         "post punk",       "city pop",        "afrobeat",
    "bluegrass",        "shoegaze",        "neo soul",        "boom bap hip hop",
    "ambient electronic","trip hop",       "reggae dub",      "cumbia",
    "flamenco",         "delta blues",     "folk acoustic",   "progressive rock",
    "dream pop",        "classic rock",    "motown soul",     "house music",
    "breakbeat",        "krautrock",       "chamber pop",     "math rock",
    "samba",            "jazz ballad",     "alt country",     "ska punk",
    "disco boogie",     "lo-fi beats",     "new wave",        "desert blues",
    "garage rock",      "orchestral",      "latin jazz",      "dubstep",
    "hard bop jazz",    "psychedelic rock","electropop",      "chicago blues",
    "trance",           "grunge",          "jazz funk",       "gospel soul",
    "baroque pop",      "synthwave",       "ethio jazz",      "surf rock",
};

constexpr std::array<const char *, 26> kDescriptors = {
    "",             "acoustic",     "instrumental", "late night",
    "underground",  "classic",      "rare groove",  "deep cuts",
    "melancholy",   "upbeat",       "experimental", "vintage",
    "warm",         "cinematic",    "minimal",      "driving",
    "groove",       "chill",        "energetic",    "brass",
    "piano",        "guitar",       "bass",         "drums",
    "tokyo",        "london",
};

} // namespace

QString normalizedTrackKey(const TrackItem &track)
{
    const QString cleanedTitle = LyricsParser::normalizeTrackTitle(track.title);
    const QString title = InnertubeParser::normalizeEditionTitle(cleanedTitle.isEmpty() ? track.title : cleanedTitle)
                              .trimmed()
                              .toLower();
    const QString rawArtist = track.artists.isEmpty() ? QString() : track.artists.first().name;
    const QString cleanedArtist = LyricsParser::normalizeArtistName(rawArtist);
    const QString artist = InnertubeParser::normalizeArtistName(cleanedArtist.isEmpty() ? rawArtist : cleanedArtist)
                               .trimmed()
                               .toLower();
    if (title.isEmpty()) {
        return QString();
    }
    return title + QLatin1Char('|') + artist;
}

RandomSeedQuery generatePureRandomQuery(QRandomGenerator *rng)
{
    QRandomGenerator *gen = rng ? rng : QRandomGenerator::global();
    const int genreIdx = static_cast<int>(gen->bounded(static_cast<quint32>(kGenres.size())));
    const QString genre = QString::fromLatin1(kGenres.at(genreIdx));

    const int year = 1968 + static_cast<int>(gen->bounded(58u)); // 1968..2025
    const bool includeYear = gen->bounded(10u) < 7;              // 70% include specific year

    const int descIdx = static_cast<int>(gen->bounded(static_cast<quint32>(kDescriptors.size())));
    const QString desc = QString::fromLatin1(kDescriptors.at(descIdx));

    QStringList parts;
    if (!desc.isEmpty() && (!includeYear || gen->bounded(2u) == 0)) {
        parts.append(desc);
    }
    parts.append(genre);
    if (includeYear) {
        parts.append(QString::number(year));
    }

    RandomSeedQuery out;
    out.query = parts.join(QLatin1Char(' '));
    out.displayLabel = out.query;
    return out;
}

QList<TrackItem> filterUnheardCandidates(const QList<TrackItem> &candidates,
                                         const QSet<QString> &knownVideoIds,
                                         const QSet<QString> &knownNormalizedKeys)
{
    QList<TrackItem> fresh;
    QSet<QString> seenFreshIds;
    QSet<QString> seenFreshKeys;
    for (const auto &t : candidates) {
        if (!t.isValid()) {
            continue;
        }
        if (t.likeStatus == QLatin1String("LIKE")) {
            continue;
        }
        if (knownVideoIds.contains(t.videoId) || seenFreshIds.contains(t.videoId)) {
            continue;
        }
        const QString key = normalizedTrackKey(t);
        if (!key.isEmpty() && (knownNormalizedKeys.contains(key) || seenFreshKeys.contains(key))) {
            continue;
        }
        seenFreshIds.insert(t.videoId);
        if (!key.isEmpty()) {
            seenFreshKeys.insert(key);
        }
        fresh.append(t);
    }
    return fresh;
}

bool playlistContainsTrack(const QList<TrackItem> &playlistTracks, const TrackItem &candidate)
{
    if (!candidate.isValid() || playlistTracks.isEmpty()) {
        return false;
    }
    const QString candidateKey = normalizedTrackKey(candidate);
    for (const auto &t : playlistTracks) {
        if (!t.videoId.isEmpty() && t.videoId == candidate.videoId) {
            return true;
        }
        if (!candidateKey.isEmpty() && normalizedTrackKey(t) == candidateKey) {
            return true;
        }
    }
    return false;
}

} // namespace KytMusic::DiscoveryHelper
