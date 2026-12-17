#pragma once

#include "YtmTypes.h"

#include <QList>
#include <QSet>
#include <QString>

class QRandomGenerator;

namespace KytMusic {

namespace DiscoveryHelper {

struct RandomSeedQuery {
    QString query;
    QString displayLabel;
};

QString normalizedTrackKey(const TrackItem &track);

RandomSeedQuery generatePureRandomQuery(QRandomGenerator *rng = nullptr);

QList<TrackItem> filterUnheardCandidates(const QList<TrackItem> &candidates,
                                         const QSet<QString> &knownVideoIds,
                                         const QSet<QString> &knownNormalizedKeys);

bool playlistContainsTrack(const QList<TrackItem> &playlistTracks, const TrackItem &candidate);

} // namespace DiscoveryHelper

} // namespace KytMusic
