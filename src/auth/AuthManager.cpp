#include "AuthManager.h"

#include "kytmusic.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <qt6keychain/keychain.h>

namespace KytMusic {

namespace {
constexpr auto kKeychainService = "org.kde.kytmusic";

const char *kBrowserExtractScript = R"py(
import json, re, sys, urllib.request
import yt_dlp.cookies as c

browser = sys.argv[1]
profile = sys.argv[2] if len(sys.argv) > 2 and sys.argv[2] else None
fetch_meta = (len(sys.argv) > 3 and sys.argv[3] == "1")
jar = c.extract_cookies_from_browser(browser, profile)
cookies = {}
for cookie in jar:
    dom = (cookie.domain or "").lower()
    if dom == "youtube.com" or dom.endswith(".youtube.com"):
        if cookie.name not in cookies or "music.youtube.com" in dom:
            cookies[cookie.name] = cookie.value
cookie_str = "; ".join(f"{k}={v}" for k, v in cookies.items())

meta = {
    "cookie": cookie_str,
    "sessionIndex": "",
    "delegatedSessionId": "",
    "visitorData": "",
    "clientVersion": "",
    "loggedIn": None,
}
if cookie_str and fetch_meta:
    try:
        ua = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
        req = urllib.request.Request("https://music.youtube.com/", headers={"User-Agent": ua, "Cookie": cookie_str})
        html = urllib.request.urlopen(req, timeout=8).read().decode("utf-8", "ignore")
        for key, out_key in (
            ("SESSION_INDEX", "sessionIndex"),
            ("DELEGATED_SESSION_ID", "delegatedSessionId"),
            ("VISITOR_DATA", "visitorData"),
            ("INNERTUBE_CLIENT_VERSION", "clientVersion"),
        ):
            m = re.search(rf'"{key}":\s*"([^"]*)"', html)
            if m:
                meta[out_key] = m.group(1)
        m_li = re.search(r'"LOGGED_IN":\s*(true|false)', html)
        if m_li:
            meta["loggedIn"] = (m_li.group(1) == "true")
    except Exception:
        pass

print(json.dumps(meta))
)py";

QString keychainKeyForAccount(const QString &accountId)
{
    return QStringLiteral("account_") + accountId;
}

QString extractCookieValue(const QString &cookieHeader, const QString &cookieName)
{
    const QStringList pairs = cookieHeader.split(QLatin1Char(';'));
    for (const QString &rawPair : pairs) {
        const QString pair = rawPair.trimmed();
        const int eq = pair.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        if (pair.left(eq).trimmed() == cookieName) {
            return pair.mid(eq + 1).trimmed();
        }
    }
    return QString();
}
} // namespace

AuthManager::AuthManager(QObject *parent)
    : QObject(parent)
{
}

AuthManager::~AuthManager()
{
    if (m_browserProcess) {
        m_browserProcess->disconnect(this);
        m_browserProcess->kill();
        m_browserProcess->waitForFinished(500);
        m_browserProcess = nullptr;
    }
    if (m_refreshProcess) {
        m_refreshProcess->disconnect(this);
        m_refreshProcess->kill();
        m_refreshProcess->waitForFinished(500);
        m_refreshProcess = nullptr;
    }
    removeRuntimeCookieJar();
}

void AuthManager::initialize()
{
    refreshDetectedBrowsers();
    loadAccountsMetadata();
    m_activeAccountId = KytMusicSettings::self()->activeAccountId();
    if (!m_activeAccountId.isEmpty()) {
        m_initializing = true;
        loadSecretsForAccount(m_activeAccountId);
    } else {
        m_initializing = false;
    }
}

void AuthManager::finishStartupInit()
{
    const bool wasInit = m_initializing;
    m_initializing = false;
    Q_UNUSED(wasInit);
    emit authStateChanged();
}

AccountInfo *AuthManager::findAccount(const QString &accountId)
{
    for (auto &acc : m_accounts) {
        if (acc.id == accountId) {
            return &acc;
        }
    }
    return nullptr;
}

const AccountInfo *AuthManager::findAccount(const QString &accountId) const
{
    for (const auto &acc : m_accounts) {
        if (acc.id == accountId) {
            return &acc;
        }
    }
    return nullptr;
}

bool AuthManager::isSignedIn() const
{
    if (m_anonymousMode) {
        return false;
    }
    return !m_activeAccountId.isEmpty()
           && !m_activeSecrets.cookieHeader.isEmpty()
           && (!m_activeSecrets.sapisid.isEmpty()
               || !m_activeSecrets.sapisid1p.isEmpty()
               || !m_activeSecrets.sapisid3p.isEmpty());
}

bool AuthManager::hasSavedAccounts() const
{
    return !m_accounts.isEmpty();
}

QString AuthManager::savedAccountLabel() const
{
    for (const auto &acc : m_accounts) {
        if (acc.id == m_activeAccountId) {
            return acc.label;
        }
    }
    if (!m_accounts.isEmpty()) {
        return m_accounts.first().label;
    }
    return QString();
}

QString AuthManager::activeAccountId() const
{
    return m_anonymousMode ? QString() : m_activeAccountId;
}

QString AuthManager::activeAccountLabel() const
{
    if (m_anonymousMode) {
        return QStringLiteral("Anonymous");
    }
    for (const auto &acc : m_accounts) {
        if (acc.id == m_activeAccountId) {
            return acc.label;
        }
    }
    return QStringLiteral("Signed out");
}

QString AuthManager::activeAuthUser() const
{
    if (m_anonymousMode) {
        return QStringLiteral("0");
    }
    return m_activeSecrets.authUser.isEmpty() ? QStringLiteral("0") : m_activeSecrets.authUser;
}

QString AuthManager::activePageId() const
{
    return m_anonymousMode ? QString() : m_activeSecrets.pageId;
}

QString AuthManager::visitorData() const
{
    return m_anonymousMode ? QString() : m_activeSecrets.visitorData;
}

QString AuthManager::clientVersion() const
{
    return m_activeSecrets.clientVersion;
}

QString AuthManager::cookieHeader() const
{
    return m_anonymousMode ? QString() : m_activeSecrets.cookieHeader;
}

QString AuthManager::sapisid() const
{
    return m_anonymousMode ? QString() : m_activeSecrets.sapisid;
}

QString AuthManager::cookieJarPath() const
{
    return m_anonymousMode ? QString() : m_cookieJarPath;
}

QString AuthManager::lastError() const
{
    return m_lastError;
}

QVariantList AuthManager::accountsVariant() const
{
    QVariantList list;
    for (const auto &acc : m_accounts) {
        list.append(QVariantMap{
            {QStringLiteral("id"), acc.id},
            {QStringLiteral("label"), acc.label},
            {QStringLiteral("authUser"), acc.authUser},
            {QStringLiteral("pageId"), acc.pageId},
            {QStringLiteral("active"), !m_anonymousMode && (acc.id == m_activeAccountId)},
        });
    }
    return list;
}

QVariantList AuthManager::detectedBrowsers() const
{
    return m_detectedBrowsers;
}

void AuthManager::refreshDetectedBrowsers()
{
    m_detectedBrowsers = detectBrowsersInHome(QDir::homePath());
    emit detectedBrowsersChanged();
}

QVariantList AuthManager::detectBrowsersInHome(const QString &homeDir)
{
    struct Candidate {
        const char *id;
        const char *displayName;
        const char *iconName;
        const char *relPath;
        bool passProfilePath;
    };

    static const Candidate kCandidates[] = {
        {"firefox", "Firefox", "firefox", ".mozilla/firefox", false},
        {"firefox", "Firefox (Flatpak)", "firefox", ".var/app/org.mozilla.firefox/.mozilla/firefox", true},
        {"brave", "Brave", "brave-browser", ".config/BraveSoftware/Brave-Browser", false},
        {"brave", "Brave (Flatpak)", "brave-browser", ".var/app/com.brave.Browser/config/BraveSoftware/Brave-Browser", true},
        {"chrome", "Google Chrome", "google-chrome", ".config/google-chrome", false},
        {"chrome", "Google Chrome (Flatpak)", "google-chrome", ".var/app/com.google.Chrome/config/google-chrome", true},
        {"chromium", "Chromium", "chromium", ".config/chromium", false},
        {"chromium", "Chromium (Flatpak)", "chromium", ".var/app/org.chromium.Chromium/config/chromium", true},
        {"vivaldi", "Vivaldi", "vivaldi", ".config/vivaldi", false},
        {"opera", "Opera", "opera", ".config/opera", false},
        {"edge", "Microsoft Edge", "microsoft-edge", ".config/microsoft-edge", false},
    };

    auto hasCookieDb = [](const QString &browserId, const QString &dirPath) {
        const QDir d(dirPath);
        if (!d.exists()) {
            return false;
        }
        if (browserId == QLatin1String("firefox")) {
            if (QFileInfo::exists(d.filePath(QStringLiteral("profiles.ini")))) {
                return true;
            }
            const auto subdirs = d.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString &sub : subdirs) {
                if (QFileInfo::exists(d.filePath(sub + QStringLiteral("/cookies.sqlite")))) {
                    return true;
                }
            }
            return false;
        }
        static const char *kChromiumCookiePaths[] = {
            "Default/Cookies",
            "Default/Network/Cookies",
            "Cookies",
            "Network/Cookies",
            "Profile 1/Cookies",
            "Profile 1/Network/Cookies",
        };
        for (const char *rel : kChromiumCookiePaths) {
            if (QFileInfo::exists(d.filePath(QString::fromLatin1(rel)))) {
                return true;
            }
        }
        return false;
    };

    QVariantList result;
    const QDir home(homeDir);
    for (const auto &c : kCandidates) {
        const QString fullPath = home.filePath(QString::fromLatin1(c.relPath));
        if (hasCookieDb(QString::fromLatin1(c.id), fullPath)) {
            result.append(QVariantMap{
                {QStringLiteral("id"), QString::fromLatin1(c.id)},
                {QStringLiteral("displayName"), QString::fromLatin1(c.displayName)},
                {QStringLiteral("iconName"), QString::fromLatin1(c.iconName)},
                {QStringLiteral("profilePath"), c.passProfilePath ? fullPath : QString()},
            });
        }
    }
    return result;
}

QPair<QString, QString> AuthManager::inferBrowserSource(const QString &label, const QVariantList &detectedBrowsers)
{
    static const QRegularExpression suffixRe(QStringLiteral(R"(\s*\(account\s+\d+\)\s*$)"),
                                             QRegularExpression::CaseInsensitiveOption);
    QString norm = label.trimmed();
    norm.remove(suffixRe);
    const QString lower = norm.trimmed().toLower();

    for (const auto &entry : detectedBrowsers) {
        const QVariantMap m = entry.toMap();
        const QString id = m.value(QStringLiteral("id")).toString();
        const QString disp = m.value(QStringLiteral("displayName")).toString();
        const QString prof = m.value(QStringLiteral("profilePath")).toString();
        if (disp.toLower() == lower || id.toLower() == lower) {
            return {id, prof};
        }
    }

    static const QPair<const char *, const char *> kFallbackMap[] = {
        {"firefox", "firefox"},
        {"brave", "brave"},
        {"google chrome", "chrome"},
        {"chrome", "chrome"},
        {"chromium", "chromium"},
        {"vivaldi", "vivaldi"},
        {"opera", "opera"},
        {"microsoft edge", "edge"},
        {"edge", "edge"},
    };
    for (const auto &pair : kFallbackMap) {
        if (lower == QLatin1String(pair.first)) {
            return {QString::fromLatin1(pair.second), QString()};
        }
    }
    return {};
}

QString AuthManager::mergeCookieHeader(const QString &existingCookieHeader, const QList<QNetworkCookie> &incoming)
{
    QList<QPair<QString, QString>> ordered;
    QHash<QString, int> indexByName;

    const QStringList existingPairs = existingCookieHeader.split(QLatin1Char(';'));
    for (const QString &rawPair : existingPairs) {
        const QString pair = rawPair.trimmed();
        const int eq = pair.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        const QString name = pair.left(eq).trimmed();
        const QString val = pair.mid(eq + 1).trimmed();
        if (name.isEmpty()) {
            continue;
        }
        if (indexByName.contains(name)) {
            ordered[indexByName.value(name)].second = val;
        } else {
            indexByName.insert(name, ordered.size());
            ordered.append({name, val});
        }
    }

    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    for (const QNetworkCookie &cookie : incoming) {
        const QString name = QString::fromUtf8(cookie.name()).trimmed();
        if (name.isEmpty()) {
            continue;
        }
        QString domain = cookie.domain().trimmed().toLower();
        if (domain.startsWith(QLatin1Char('.'))) {
            domain = domain.mid(1);
        }
        if (!domain.isEmpty() && domain != QLatin1String("youtube.com")
            && !domain.endsWith(QLatin1String(".youtube.com"))) {
            continue;
        }

        const QString value = QString::fromUtf8(cookie.value()).trimmed();
        const bool expired = (!cookie.isSessionCookie() && cookie.expirationDate().isValid()
                              && cookie.expirationDate().toUTC() <= nowUtc)
                             || value.compare(QStringLiteral("deleted"), Qt::CaseInsensitive) == 0;
        if (expired) {
            if (indexByName.contains(name)) {
                const int idx = indexByName.value(name);
                ordered.removeAt(idx);
                indexByName.clear();
                for (int i = 0; i < ordered.size(); ++i) {
                    indexByName.insert(ordered.at(i).first, i);
                }
            }
            continue;
        }

        if (indexByName.contains(name)) {
            ordered[indexByName.value(name)].second = value;
        } else {
            indexByName.insert(name, ordered.size());
            ordered.append({name, value});
        }
    }

    QStringList serialized;
    serialized.reserve(ordered.size());
    for (const auto &entry : ordered) {
        serialized.append(entry.first + QLatin1Char('=') + entry.second);
    }
    return serialized.join(QStringLiteral("; "));
}

QString AuthManager::formatFriendlyBrowserError(const QString &rawError, const QString &browserName)
{
    const QString lower = rawError.toLower();
    const QString browser = browserName.isEmpty() ? QStringLiteral("your browser") : browserName;

    if (lower.contains(QStringLiteral("no module named 'yt_dlp'"))
        || lower.contains(QStringLiteral("no module named \"yt_dlp\""))) {
        return QStringLiteral("Automatic browser sign-in needs yt-dlp installed on your system. You can still sign in using the manual option below.");
    }
    if (lower.contains(QStringLiteral("database is locked"))
        || lower.contains(QStringLiteral("locked"))
        || lower.contains(QStringLiteral("permission denied"))) {
        return QStringLiteral("%1 is currently locking its cookie database. Close %1 completely, then try again (or use the manual option below).")
            .arg(browser);
    }
    if (lower.contains(QStringLiteral("keyring"))
        || lower.contains(QStringLiteral("kwallet"))
        || lower.contains(QStringLiteral("secretstorage"))
        || lower.contains(QStringLiteral("decrypt"))) {
        return QStringLiteral("Could not unlock %1's encrypted cookies. Make sure your desktop keyring/KWallet is unlocked, or use the manual option below.")
            .arg(browser);
    }
    if (lower.contains(QStringLiteral("could not find")) && lower.contains(QStringLiteral("profile"))) {
        return QStringLiteral("Could not find a profile for %1. Make sure you have opened %1 and signed in to YouTube Music first.")
            .arg(browser);
    }
    if (lower.contains(QStringLiteral("timed out"))) {
        return QStringLiteral("Reading your session from %1 took too long. Please try again or unlock any keyring prompt.").arg(browser);
    }
    return QStringLiteral("You aren't signed in to YouTube Music in %1 yet. Open YouTube Music in %1, sign in to your Google account, then click %1 again.")
        .arg(browser);
}

void AuthManager::clearError()
{
    if (!m_lastError.isEmpty()) {
        m_lastError.clear();
        emit authError(QString());
    }
}

void AuthManager::setBusy(bool busy, const QString &message)
{
    m_busy = busy;
    m_busyMessage = message;
    emit busyChanged();
}

void AuthManager::signInFromBrowser(const QString &browserId,
                                      const QString &profilePath,
                                      const QString &displayName,
                                      int authUserIndex)
{
    if (browserId.trimmed().isEmpty()) {
        return;
    }

    if (m_browserProcess) {
        m_browserProcess->disconnect(this);
        m_browserProcess->kill();
        m_browserProcess->deleteLater();
        m_browserProcess = nullptr;
    }

    clearError();
    const QString labelName = displayName.trimmed().isEmpty() ? browserId : displayName.trimmed();
    setBusy(true, QStringLiteral("Checking your YouTube Music sign-in in %1…").arg(labelName));

    auto *proc = new QProcess(this);
    m_browserProcess = proc;

    auto *timeoutTimer = new QTimer(proc);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, proc, [this, proc, labelName]() {
        if (m_browserProcess == proc && proc->state() != QProcess::NotRunning) {
            proc->kill();
            m_lastError = formatFriendlyBrowserError(QStringLiteral("timed out"), labelName);
            setBusy(false);
            emit authError(m_lastError);
        }
    });
    timeoutTimer->start(20000);

    connect(proc, &QProcess::finished, this,
            [this, proc, labelName, browserId, profilePath, authUserIndex](int exitCode, QProcess::ExitStatus exitStatus) {
                const bool isCurrent = (m_browserProcess == proc);
                if (isCurrent) {
                    m_browserProcess = nullptr;
                }
                const QByteArray stdoutBytes = proc->readAllStandardOutput().trimmed();
                const QString stderrText = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                proc->deleteLater();

                if (!isCurrent) {
                    return;
                }

                setBusy(false);

                if (exitStatus != QProcess::NormalExit || exitCode != 0) {
                    m_lastError = formatFriendlyBrowserError(stderrText, labelName);
                    emit authError(m_lastError);
                    return;
                }

                const QJsonObject meta = QJsonDocument::fromJson(stdoutBytes).object();
                const QString cookieStr = meta.value(QStringLiteral("cookie")).toString();
                if (meta.contains(QStringLiteral("loggedIn"))
                    && meta.value(QStringLiteral("loggedIn")).isBool()
                    && !meta.value(QStringLiteral("loggedIn")).toBool()) {
                    m_lastError = formatFriendlyBrowserError(QStringLiteral("not signed in"), labelName);
                    emit authError(m_lastError);
                    return;
                }

                AccountSecrets parsed = parseImportedHeaders(cookieStr);
                if (parsed.cookieHeader.isEmpty() || parsed.sapisid.isEmpty()) {
                    m_lastError = formatFriendlyBrowserError(QStringLiteral("not signed in"), labelName);
                    emit authError(m_lastError);
                    return;
                }

                const QString detectedIdx = meta.value(QStringLiteral("sessionIndex")).toString().trimmed();
                if (authUserIndex >= 0) {
                    parsed.authUser = QString::number(authUserIndex);
                } else {
                    parsed.authUser = detectedIdx.isEmpty() ? QStringLiteral("0") : detectedIdx;
                }
                parsed.pageId = meta.value(QStringLiteral("delegatedSessionId")).toString().trimmed();
                parsed.visitorData = meta.value(QStringLiteral("visitorData")).toString().trimmed();
                parsed.clientVersion = meta.value(QStringLiteral("clientVersion")).toString().trimmed();

                const int idxNum = parsed.authUser.toInt();
                const QString finalLabel = (authUserIndex >= 0 && idxNum > 0)
                                               ? QStringLiteral("%1 (Account %2)").arg(labelName).arg(idxNum + 1)
                                               : labelName;
                saveNewAccount(finalLabel, parsed, browserId, profilePath);
            });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, labelName](QProcess::ProcessError) {
        const bool isCurrent = (m_browserProcess == proc);
        if (isCurrent) {
            m_browserProcess = nullptr;
        }
        const QString err = proc->errorString();
        proc->deleteLater();
        if (isCurrent) {
            setBusy(false);
            m_lastError = QStringLiteral("Could not start automatic browser import (%1). You can use the manual option below.").arg(err);
            emit authError(m_lastError);
        }
    });

    proc->start(QStringLiteral("python3"),
                {QStringLiteral("-c"), QString::fromUtf8(kBrowserExtractScript), browserId, profilePath, QStringLiteral("1")});
}

void AuthManager::refreshActiveSession(bool forceReload)
{
    if (m_anonymousMode) {
        return;
    }
    refreshActiveAccountFromBrowser(true, forceReload, false);
}

void AuthManager::mergeResponseCookies(const QList<QNetworkCookie> &cookies)
{
    if (!isSignedIn() || cookies.isEmpty()) {
        return;
    }
    const QString merged = mergeCookieHeader(m_activeSecrets.cookieHeader, cookies);
    if (merged.isEmpty() || merged == m_activeSecrets.cookieHeader) {
        return;
    }

    m_activeSecrets.cookieHeader = merged;
    const AccountSecrets reparsed = parseImportedHeaders(merged);
    if (!reparsed.sapisid.isEmpty()) {
        m_activeSecrets.sapisid = reparsed.sapisid;
    }
    if (!reparsed.sapisid1p.isEmpty()) {
        m_activeSecrets.sapisid1p = reparsed.sapisid1p;
    }
    if (!reparsed.sapisid3p.isEmpty()) {
        m_activeSecrets.sapisid3p = reparsed.sapisid3p;
    }
    updateRuntimeCookieJar();
    writeSecretsForAccount(m_activeAccountId, m_activeSecrets);
}

void AuthManager::notifyServerLoggedOut()
{
    if (!isSignedIn()) {
        return;
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (now - m_lastAutoRecoveryEpoch < 30) {
        return;
    }
    m_lastAutoRecoveryEpoch = now;

    const AccountInfo *acc = findAccount(m_activeAccountId);
    if (acc && !acc->browserId.isEmpty()) {
        refreshActiveAccountFromBrowser(true, true, false);
    } else {
        emit sessionExpiredNotice(QStringLiteral("Your YouTube Music session expired. Please sign in again in Settings."));
    }
}

void AuthManager::refreshActiveAccountFromBrowser(bool fetchWebMeta, bool forceNotify, bool isStartupSync)
{
    if (m_anonymousMode) {
        if (isStartupSync && m_initializing) {
            finishStartupInit();
        }
        return;
    }
    AccountInfo *acc = findAccount(m_activeAccountId);
    if (acc && acc->browserId.isEmpty()) {
        const auto inferred = inferBrowserSource(acc->label, m_detectedBrowsers);
        acc->browserId = inferred.first;
        acc->profilePath = inferred.second;
    }
    if (!acc || acc->browserId.isEmpty()) {
        if (isStartupSync) {
            finishStartupInit();
        } else if (forceNotify) {
            emit authStateChanged();
        }
        return;
    }

    if (m_refreshProcess) {
        if (isStartupSync && m_initializing) {
            finishStartupInit();
        }
        return;
    }

    const QString targetAccountId = acc->id;
    const QString browserId = acc->browserId;
    const QString profilePath = acc->profilePath;
    const bool needWebMeta = fetchWebMeta || m_activeSecrets.visitorData.isEmpty() || m_activeSecrets.clientVersion.isEmpty();

    auto *proc = new QProcess(this);
    m_refreshProcess = proc;

    auto *timeoutTimer = new QTimer(proc);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, proc, [this, proc, isStartupSync]() {
        if (m_refreshProcess == proc && proc->state() != QProcess::NotRunning) {
            proc->kill();
            if (isStartupSync && m_initializing) {
                finishStartupInit();
            }
        }
    });
    timeoutTimer->start(isStartupSync ? 3000 : 12000);

    connect(proc, &QProcess::finished, this,
            [this, proc, targetAccountId, needWebMeta, forceNotify, isStartupSync](int exitCode, QProcess::ExitStatus exitStatus) {
                const bool isCurrent = (m_refreshProcess == proc);
                if (isCurrent) {
                    m_refreshProcess = nullptr;
                }
                const QByteArray stdoutBytes = proc->readAllStandardOutput().trimmed();
                proc->deleteLater();

                if (!isCurrent) {
                    return;
                }
                if (m_activeAccountId != targetAccountId) {
                    if (isStartupSync && m_initializing) {
                        finishStartupInit();
                    }
                    return;
                }

                bool updated = false;
                bool expired = false;
                if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                    const QJsonObject meta = QJsonDocument::fromJson(stdoutBytes).object();
                    const QString cookieStr = meta.value(QStringLiteral("cookie")).toString();
                    if (meta.contains(QStringLiteral("loggedIn"))
                        && meta.value(QStringLiteral("loggedIn")).isBool()
                        && !meta.value(QStringLiteral("loggedIn")).toBool()) {
                        expired = true;
                    } else {
                        const AccountSecrets parsed = parseImportedHeaders(cookieStr);
                        if (!parsed.cookieHeader.isEmpty() && !parsed.sapisid.isEmpty()) {
                            bool dirty = (m_activeSecrets.cookieHeader != parsed.cookieHeader);
                            m_activeSecrets.cookieHeader = parsed.cookieHeader;
                            m_activeSecrets.sapisid = parsed.sapisid;
                            m_activeSecrets.sapisid1p = parsed.sapisid1p;
                            m_activeSecrets.sapisid3p = parsed.sapisid3p;

                            const QString vData = meta.value(QStringLiteral("visitorData")).toString().trimmed();
                            if (!vData.isEmpty() && vData != m_activeSecrets.visitorData) {
                                m_activeSecrets.visitorData = vData;
                                dirty = true;
                            }
                            const QString cVer = meta.value(QStringLiteral("clientVersion")).toString().trimmed();
                            if (!cVer.isEmpty() && cVer != m_activeSecrets.clientVersion) {
                                m_activeSecrets.clientVersion = cVer;
                                dirty = true;
                            }
                            const QString pId = meta.value(QStringLiteral("delegatedSessionId")).toString().trimmed();
                            if (!pId.isEmpty() && pId != m_activeSecrets.pageId) {
                                m_activeSecrets.pageId = pId;
                                dirty = true;
                            }
                            const QString sIdx = meta.value(QStringLiteral("sessionIndex")).toString().trimmed();
                            if (m_activeSecrets.authUser.isEmpty() && !sIdx.isEmpty()) {
                                m_activeSecrets.authUser = sIdx;
                                dirty = true;
                            }

                            if (dirty) {
                                writeSecretsForAccount(m_activeAccountId, m_activeSecrets);
                                updateRuntimeCookieJar();
                            }
                            updated = dirty;
                        } else if (needWebMeta) {
                            expired = true;
                        }
                    }
                } else if (needWebMeta) {
                    expired = true;
                }

                if (isStartupSync && m_initializing) {
                    finishStartupInit();
                    return;
                }

                if (expired && needWebMeta) {
                    emit sessionExpiredNotice(QStringLiteral("Your YouTube Music session expired. Sign in again in Settings to restore your library and recommendations."));
                    return;
                }

                if (updated || forceNotify) {
                    emit authStateChanged();
                }
            });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, isStartupSync](QProcess::ProcessError) {
        const bool isCurrent = (m_refreshProcess == proc);
        if (isCurrent) {
            m_refreshProcess = nullptr;
        }
        proc->deleteLater();
        if (isCurrent && isStartupSync && m_initializing) {
            finishStartupInit();
        }
    });

    proc->start(QStringLiteral("python3"),
                {QStringLiteral("-c"),
                 QString::fromUtf8(kBrowserExtractScript),
                 browserId,
                 profilePath,
                 needWebMeta ? QStringLiteral("1") : QStringLiteral("0")});
}

QString AuthManager::computeSapisidHash(const QString &sapisid, const QString &origin, qint64 timestampSeconds)
{
    if (sapisid.isEmpty()) {
        return QString();
    }
    const qint64 ts = (timestampSeconds >= 0) ? timestampSeconds : QDateTime::currentSecsSinceEpoch();
    const QByteArray input = QStringLiteral("%1 %2 %3").arg(ts).arg(sapisid, origin).toUtf8();
    const QByteArray digest = QCryptographicHash::hash(input, QCryptographicHash::Sha1).toHex();
    return QStringLiteral("SAPISIDHASH %1_%2").arg(ts).arg(QString::fromLatin1(digest));
}

QString AuthManager::computeAuthorizationHeader(const QString &sapisid,
                                                const QString &sapisid1p,
                                                const QString &sapisid3p,
                                                const QString &origin,
                                                qint64 timestampSeconds)
{
    const qint64 ts = (timestampSeconds >= 0) ? timestampSeconds : QDateTime::currentSecsSinceEpoch();
    auto hashWith = [ts, &origin](const QString &scheme, const QString &secret) {
        const QByteArray input = QStringLiteral("%1 %2 %3").arg(ts).arg(secret, origin).toUtf8();
        const QByteArray digest = QCryptographicHash::hash(input, QCryptographicHash::Sha1).toHex();
        return QStringLiteral("%1 %2_%3").arg(scheme).arg(ts).arg(QString::fromLatin1(digest));
    };

    QStringList parts;
    const QString primary = !sapisid.isEmpty() ? sapisid : (!sapisid3p.isEmpty() ? sapisid3p : sapisid1p);
    if (!primary.isEmpty()) {
        parts.append(hashWith(QStringLiteral("SAPISIDHASH"), primary));
    }
    if (!sapisid1p.isEmpty()) {
        parts.append(hashWith(QStringLiteral("SAPISID1PHASH"), sapisid1p));
    }
    if (!sapisid3p.isEmpty()) {
        parts.append(hashWith(QStringLiteral("SAPISID3PHASH"), sapisid3p));
    }
    return parts.join(QLatin1Char(' '));
}

AccountSecrets AuthManager::parseImportedHeaders(const QString &rawInput)
{
    AccountSecrets secrets;
    const QString trimmed = rawInput.trimmed();
    if (trimmed.isEmpty()) {
        return secrets;
    }

    // Handle curl snippets (-H 'Cookie: ...' or -b '...')
    static const QRegularExpression curlCookieFlag(QStringLiteral(R"((?:-b|--cookie)\s+['"]([^'"]+)['"])"));
    static const QRegularExpression curlHeaderFlag(QStringLiteral(R"(-H\s+['"]([^'"]+)['"])"));

    QStringList lines;
    if (trimmed.startsWith(QStringLiteral("curl "), Qt::CaseInsensitive)) {
        auto bMatch = curlCookieFlag.match(trimmed);
        if (bMatch.hasMatch()) {
            secrets.cookieHeader = bMatch.captured(1).trimmed();
        }
        auto hIt = curlHeaderFlag.globalMatch(trimmed);
        while (hIt.hasNext()) {
            lines.append(hIt.next().captured(1));
        }
    } else {
        lines = trimmed.split(QLatin1Char('\n'));
    }

    bool foundNamedCookieHeader = false;
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon > 0) {
            const QString key = line.left(colon).trimmed().toLower();
            const QString val = line.mid(colon + 1).trimmed();
            if (key == QStringLiteral("cookie")) {
                secrets.cookieHeader = val;
                foundNamedCookieHeader = true;
            } else if (key == QStringLiteral("x-goog-authuser")) {
                secrets.authUser = val;
            } else if (key == QStringLiteral("x-goog-pageid")) {
                secrets.pageId = val;
            }
        }
    }

    // If user pasted a raw cookie string directly without "Cookie:" prefix
    if (!foundNamedCookieHeader && secrets.cookieHeader.isEmpty() && trimmed.contains(QLatin1Char('='))) {
        secrets.cookieHeader = trimmed;
    }

    secrets.sapisid = extractCookieValue(secrets.cookieHeader, QStringLiteral("SAPISID"));
    secrets.sapisid1p = extractCookieValue(secrets.cookieHeader, QStringLiteral("__Secure-1PAPISID"));
    secrets.sapisid3p = extractCookieValue(secrets.cookieHeader, QStringLiteral("__Secure-3PAPISID"));
    if (secrets.sapisid.isEmpty()) {
        secrets.sapisid = !secrets.sapisid3p.isEmpty() ? secrets.sapisid3p : secrets.sapisid1p;
    }
    if (secrets.authUser.isEmpty()) {
        secrets.authUser = QStringLiteral("0");
    }

    return secrets;
}

QString AuthManager::formatNetscapeCookieJar(const QString &cookieHeader)
{
    QString out = QStringLiteral("# Netscape HTTP Cookie File\n");
    const qint64 expiry = QDateTime::currentSecsSinceEpoch() + 86400LL * 365LL;
    const QStringList pairs = cookieHeader.split(QLatin1Char(';'));
    for (const QString &rawPair : pairs) {
        const QString pair = rawPair.trimmed();
        const int eq = pair.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        const QString name = pair.left(eq).trimmed();
        const QString value = pair.mid(eq + 1).trimmed();
        if (name.isEmpty()) {
            continue;
        }
        const QString secure = (name.startsWith(QStringLiteral("__Secure-")) || name.startsWith(QStringLiteral("__Host-")))
                                   ? QStringLiteral("TRUE")
                                   : QStringLiteral("FALSE");
        out.append(QStringLiteral(".youtube.com\tTRUE\t/\t%1\t%2\t%3\t%4\n")
                       .arg(secure)
                       .arg(expiry)
                       .arg(name, value));
    }
    return out;
}

QString AuthManager::authorizationHeader(const QString &origin) const
{
    if (m_anonymousMode) {
        return QString();
    }
    return computeAuthorizationHeader(m_activeSecrets.sapisid,
                                      m_activeSecrets.sapisid1p,
                                      m_activeSecrets.sapisid3p,
                                      origin);
}

void AuthManager::importAccountFromHeaders(const QString &label, const QString &rawInput)
{
    const AccountSecrets parsed = parseImportedHeaders(rawInput);
    if (parsed.cookieHeader.isEmpty() || parsed.sapisid.isEmpty()) {
        m_lastError = QStringLiteral("That text didn't include a YouTube Music sign-in session. Make sure you're signed in at music.youtube.com, or try one of the browser buttons above.");
        emit authError(m_lastError);
        return;
    }

    const QString finalLabel = label.trimmed().isEmpty()
                                   ? QStringLiteral("YouTube Music (%1)").arg(parsed.authUser)
                                   : label.trimmed();
    saveNewAccount(finalLabel, parsed);
}

void AuthManager::saveNewAccount(const QString &label,
                                 const AccountSecrets &secrets,
                                 const QString &browserId,
                                 const QString &profilePath)
{
    m_lastError.clear();
    m_initializing = false;
    m_anonymousMode = false;
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);

    m_accounts.append(AccountInfo{id, label, secrets.authUser, secrets.pageId, browserId, profilePath});
    m_activeAccountId = id;
    m_activeSecrets = secrets;

    saveAccountsMetadata();
    KytMusicSettings::self()->setActiveAccountId(id);
    KytMusicSettings::self()->save();

    writeSecretsForAccount(id, secrets);
    updateRuntimeCookieJar();
    emit authError(QString());
    emit authStateChanged();
    emit signInSucceeded();
}

void AuthManager::switchAccount(const QString &accountId)
{
    if (accountId == m_activeAccountId && !m_anonymousMode) {
        return;
    }
    m_initializing = false;
    m_anonymousMode = false;
    if (m_refreshProcess) {
        m_refreshProcess->disconnect(this);
        m_refreshProcess->kill();
        m_refreshProcess->deleteLater();
        m_refreshProcess = nullptr;
    }
    if (accountId == m_activeAccountId && !m_activeSecrets.cookieHeader.isEmpty()) {
        updateRuntimeCookieJar();
        emit authStateChanged();
        return;
    }
    m_activeAccountId = accountId;
    KytMusicSettings::self()->setActiveAccountId(accountId);
    KytMusicSettings::self()->save();
    loadSecretsForAccount(accountId);
}

void AuthManager::removeAccount(const QString &accountId)
{
    for (int i = 0; i < m_accounts.size(); ++i) {
        if (m_accounts.at(i).id == accountId) {
            m_accounts.removeAt(i);
            break;
        }
    }
    deleteSecretsForAccount(accountId);
    saveAccountsMetadata();

    if (m_activeAccountId == accountId) {
        if (!m_accounts.isEmpty()) {
            switchAccount(m_accounts.first().id);
        } else {
            signOut();
        }
    } else {
        emit authStateChanged();
    }
}

void AuthManager::signOut()
{
    m_initializing = false;
    m_anonymousMode = false;
    if (m_refreshProcess) {
        m_refreshProcess->disconnect(this);
        m_refreshProcess->kill();
        m_refreshProcess->deleteLater();
        m_refreshProcess = nullptr;
    }
    if (!m_activeAccountId.isEmpty()) {
        deleteSecretsForAccount(m_activeAccountId);
        for (int i = 0; i < m_accounts.size(); ++i) {
            if (m_accounts.at(i).id == m_activeAccountId) {
                m_accounts.removeAt(i);
                break;
            }
        }
        saveAccountsMetadata();
    }
    m_activeAccountId.clear();
    m_activeSecrets = AccountSecrets{};
    KytMusicSettings::self()->setActiveAccountId(QString());
    KytMusicSettings::self()->save();
    removeRuntimeCookieJar();
    emit authStateChanged();
}

void AuthManager::setAnonymousMode(bool enabled)
{
    if (enabled == m_anonymousMode) {
        return;
    }
    if (m_refreshProcess) {
        m_refreshProcess->disconnect(this);
        m_refreshProcess->kill();
        m_refreshProcess->deleteLater();
        m_refreshProcess = nullptr;
    }
    if (enabled) {
        emit beforeAnonymousModeEntered();
        m_anonymousMode = true;
        emit authStateChanged();
        return;
    }

    m_anonymousMode = false;
    if (m_activeAccountId.isEmpty() && !m_accounts.isEmpty()) {
        switchAccount(m_accounts.first().id);
        return;
    }
    emit authStateChanged();
}

void AuthManager::toggleAnonymousMode()
{
    setAnonymousMode(!m_anonymousMode);
}

void AuthManager::setTestSessionState(const QString &label,
                                      const AccountSecrets &secrets,
                                      const QString &cookieJarPath)
{
    const QString id = QStringLiteral("test-account-1");
    m_accounts = {AccountInfo{id, label, secrets.authUser, secrets.pageId, QString(), QString()}};
    m_activeAccountId = id;
    m_activeSecrets = secrets;
    m_cookieJarPath = cookieJarPath;
    m_anonymousMode = false;
    emit authStateChanged();
}

void AuthManager::loadAccountsMetadata()
{
    m_accounts.clear();
    bool upgraded = false;
    const QJsonDocument doc = QJsonDocument::fromJson(KytMusicSettings::self()->accountsJson().toUtf8());
    for (const auto &val : doc.array()) {
        const QJsonObject obj = val.toObject();
        AccountInfo info;
        info.id = obj.value(QStringLiteral("id")).toString();
        info.label = obj.value(QStringLiteral("label")).toString();
        info.authUser = obj.value(QStringLiteral("authUser")).toString(QStringLiteral("0"));
        info.pageId = obj.value(QStringLiteral("pageId")).toString();
        info.browserId = obj.value(QStringLiteral("browserId")).toString();
        info.profilePath = obj.value(QStringLiteral("profilePath")).toString();
        if (!info.id.isEmpty()) {
            if (info.browserId.isEmpty()) {
                const auto inferred = inferBrowserSource(info.label, m_detectedBrowsers);
                if (!inferred.first.isEmpty()) {
                    info.browserId = inferred.first;
                    if (info.profilePath.isEmpty()) {
                        info.profilePath = inferred.second;
                    }
                    upgraded = true;
                }
            }
            m_accounts.append(std::move(info));
        }
    }
    if (upgraded) {
        saveAccountsMetadata();
    }
}

void AuthManager::saveAccountsMetadata() const
{
    QJsonArray arr;
    for (const auto &acc : m_accounts) {
        arr.append(QJsonObject{
            {QStringLiteral("id"), acc.id},
            {QStringLiteral("label"), acc.label},
            {QStringLiteral("authUser"), acc.authUser},
            {QStringLiteral("pageId"), acc.pageId},
            {QStringLiteral("browserId"), acc.browserId},
            {QStringLiteral("profilePath"), acc.profilePath},
        });
    }
    KytMusicSettings::self()->setAccountsJson(QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    KytMusicSettings::self()->save();
}

void AuthManager::loadSecretsForAccount(const QString &accountId)
{
    if (accountId.isEmpty()) {
        m_activeSecrets = AccountSecrets{};
        removeRuntimeCookieJar();
        if (m_initializing) {
            finishStartupInit();
        } else {
            emit authStateChanged();
        }
        return;
    }

    auto *job = new QKeychain::ReadPasswordJob(QString::fromLatin1(kKeychainService), this);
    job->setKey(keychainKeyForAccount(accountId));
    job->setAutoDelete(true);
    connect(job, &QKeychain::Job::finished, this, [this, job, accountId]() {
        if (m_activeAccountId != accountId) {
            return;
        }
        const bool isStartup = m_initializing;
        if (job->error() == QKeychain::NoError) {
            const QJsonObject obj = QJsonDocument::fromJson(job->textData().toUtf8()).object();
            m_activeSecrets.cookieHeader = obj.value(QStringLiteral("cookieHeader")).toString();
            m_activeSecrets.sapisid = obj.value(QStringLiteral("sapisid")).toString();
            m_activeSecrets.sapisid1p = obj.value(QStringLiteral("sapisid1p")).toString();
            m_activeSecrets.sapisid3p = obj.value(QStringLiteral("sapisid3p")).toString();
            if (m_activeSecrets.sapisid1p.isEmpty() || m_activeSecrets.sapisid3p.isEmpty()) {
                const AccountSecrets reparsed = parseImportedHeaders(m_activeSecrets.cookieHeader);
                if (m_activeSecrets.sapisid1p.isEmpty()) {
                    m_activeSecrets.sapisid1p = reparsed.sapisid1p;
                }
                if (m_activeSecrets.sapisid3p.isEmpty()) {
                    m_activeSecrets.sapisid3p = reparsed.sapisid3p;
                }
            }
            m_activeSecrets.authUser = obj.value(QStringLiteral("authUser")).toString(QStringLiteral("0"));
            m_activeSecrets.pageId = obj.value(QStringLiteral("pageId")).toString();
            m_activeSecrets.visitorData = obj.value(QStringLiteral("visitorData")).toString();
            m_activeSecrets.clientVersion = obj.value(QStringLiteral("clientVersion")).toString();
            updateRuntimeCookieJar();

            const AccountInfo *acc = findAccount(accountId);
            if (acc && !acc->browserId.isEmpty()) {
                refreshActiveAccountFromBrowser(false, true, isStartup);
                return;
            }
        } else if (job->error() != QKeychain::EntryNotFound) {
            m_lastError = QStringLiteral("Keychain read failed: %1").arg(job->errorString());
            emit authError(m_lastError);
        }

        if (isStartup) {
            finishStartupInit();
        } else {
            emit authStateChanged();
        }
    });
    job->start();
}

void AuthManager::writeSecretsForAccount(const QString &accountId, const AccountSecrets &secrets)
{
    const QJsonObject payload{
        {QStringLiteral("cookieHeader"), secrets.cookieHeader},
        {QStringLiteral("sapisid"), secrets.sapisid},
        {QStringLiteral("sapisid1p"), secrets.sapisid1p},
        {QStringLiteral("sapisid3p"), secrets.sapisid3p},
        {QStringLiteral("authUser"), secrets.authUser},
        {QStringLiteral("pageId"), secrets.pageId},
        {QStringLiteral("visitorData"), secrets.visitorData},
        {QStringLiteral("clientVersion"), secrets.clientVersion},
    };
    auto *job = new QKeychain::WritePasswordJob(QString::fromLatin1(kKeychainService), this);
    job->setKey(keychainKeyForAccount(accountId));
    job->setTextData(QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact)));
    job->setAutoDelete(true);
    connect(job, &QKeychain::Job::finished, this, [this, job]() {
        if (job->error() != QKeychain::NoError) {
            m_lastError = QStringLiteral("Failed to store credentials in KWallet/Secret Service: %1").arg(job->errorString());
            emit authError(m_lastError);
        }
    });
    job->start();
}

void AuthManager::deleteSecretsForAccount(const QString &accountId)
{
    auto *job = new QKeychain::DeletePasswordJob(QString::fromLatin1(kKeychainService), this);
    job->setKey(keychainKeyForAccount(accountId));
    job->setAutoDelete(true);
    job->start();
}

void AuthManager::updateRuntimeCookieJar()
{
    if (!isSignedIn()) {
        removeRuntimeCookieJar();
        return;
    }

    QString dirPath = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dirPath.isEmpty()) {
        dirPath = QDir::tempPath();
    }
    QDir().mkpath(dirPath);
    const QString path = dirPath + QStringLiteral("/kytmusic-cookies.txt");

    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        file.write(formatNetscapeCookieJar(m_activeSecrets.cookieHeader).toUtf8());
        file.close();
        m_cookieJarPath = path;
    }
}

void AuthManager::removeRuntimeCookieJar()
{
    if (!m_cookieJarPath.isEmpty()) {
        QFile::remove(m_cookieJarPath);
        m_cookieJarPath.clear();
    }
}

} // namespace KytMusic
