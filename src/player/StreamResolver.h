#pragma once

#include "ytm/YtmTypes.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>
#include <functional>

class QProcess;

namespace KytMusic {

class AuthManager;

struct ResolvedStream {
    QString videoId;
    QString audioUrl;
    QString audioCodec;
    int audioBitrateKbps = 0;
    QString formatId;
    QString userAgent;
    QMap<QString, QString> httpHeaders;
    double loudnessDb = 0.0;
    qint64 resolvedAtEpoch = 0;
    qint64 availableAtEpoch = 0;
    int resolverTier = 0;
    CreditsData credits;

    bool isValid() const { return !videoId.isEmpty() && !audioUrl.isEmpty(); }
    bool isExpired(qint64 nowEpoch) const;
};

class StreamResolver : public QObject
{
    Q_OBJECT

public:
    enum class ResolveTier {
        FastDirect = 0,
        AuthedHybrid = 1,
        AuthedDefault = 2,
    };

    explicit StreamResolver(AuthManager *auth, QObject *parent = nullptr);
    ~StreamResolver() override;

    using ResolveCallback = std::function<void(const ResolvedStream &, const QString &error)>;
    using VersionCallback = std::function<void(const QString &version, const QString &error)>;

    void resolve(const QString &videoId, ResolveCallback cb, int startTier = 0);
    void prefetch(const QString &videoId);
    void invalidate(const QString &videoId);
    void clearCache();
    void cancelActive();
    void checkYtDlpVersion(VersionCallback cb);

    QStringList buildYtDlpArgs(const QString &videoId, int tier) const;

    static ResolvedStream parseYtDlpJson(const QByteArray &jsonBytes,
                                         const QString &videoId,
                                         qint64 nowEpoch = -1,
                                         const QString &audioQuality = QStringLiteral("high"));

private:
    void resolveAttempt(const QString &videoId, int tier, ResolveCallback cb);

    AuthManager *m_auth = nullptr;
    QHash<QString, ResolvedStream> m_cache;
    QProcess *m_activeProcess = nullptr;
    QString m_activeVideoId;
    QProcess *m_prefetchProcess = nullptr;
    QString m_prefetchVideoId;
    QList<ResolveCallback> m_prefetchWaiters;
};

} // namespace KytMusic
