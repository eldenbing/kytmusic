#pragma once

#include <QList>
#include <QNetworkCookie>
#include <QObject>
#include <QPair>
#include <QString>
#include <QVariantList>

class QProcess;

namespace KytMusic {

struct AccountInfo {
    QString id;
    QString label;
    QString authUser;
    QString pageId;
    QString browserId;
    QString profilePath;
};

struct AccountSecrets {
    QString cookieHeader;
    QString sapisid;
    QString sapisid1p;
    QString sapisid3p;
    QString authUser = QStringLiteral("0");
    QString pageId;
    QString visitorData;
    QString clientVersion;
};

class AuthManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool signedIn READ isSignedIn NOTIFY authStateChanged)
    Q_PROPERTY(bool anonymousMode READ isAnonymousMode NOTIFY authStateChanged)
    Q_PROPERTY(bool hasSavedAccounts READ hasSavedAccounts NOTIFY authStateChanged)
    Q_PROPERTY(QString savedAccountLabel READ savedAccountLabel NOTIFY authStateChanged)
    Q_PROPERTY(QString activeAccountId READ activeAccountId NOTIFY authStateChanged)
    Q_PROPERTY(QString activeAccountLabel READ activeAccountLabel NOTIFY authStateChanged)
    Q_PROPERTY(QString activeAuthUser READ activeAuthUser NOTIFY authStateChanged)
    Q_PROPERTY(QVariantList accounts READ accountsVariant NOTIFY authStateChanged)
    Q_PROPERTY(QVariantList detectedBrowsers READ detectedBrowsers NOTIFY detectedBrowsersChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QString busyMessage READ busyMessage NOTIFY busyChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY authError)

public:
    explicit AuthManager(QObject *parent = nullptr);
    ~AuthManager() override;

    void initialize();

    bool isSignedIn() const;
    bool isAnonymousMode() const { return m_anonymousMode; }
    bool hasSavedAccounts() const;
    QString savedAccountLabel() const;
    QString activeAccountId() const;
    QString activeAccountLabel() const;
    QString activeAuthUser() const;
    QString activePageId() const;
    QString visitorData() const;
    QString clientVersion() const;
    QString cookieHeader() const;
    QString sapisid() const;
    QString cookieJarPath() const;
    QString lastError() const;
    QVariantList accountsVariant() const;
    QVariantList detectedBrowsers() const;
    bool isBusy() const { return m_busy; }
    QString busyMessage() const { return m_busyMessage; }
    bool isInitializing() const { return m_initializing; }

    Q_INVOKABLE void refreshDetectedBrowsers();
    Q_INVOKABLE void signInFromBrowser(const QString &browserId,
                                         const QString &profilePath,
                                         const QString &displayName,
                                         int authUserIndex = -1);
    Q_INVOKABLE void importAccountFromHeaders(const QString &label, const QString &rawInput);
    Q_INVOKABLE void switchAccount(const QString &accountId);
    Q_INVOKABLE void removeAccount(const QString &accountId);
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void setAnonymousMode(bool enabled);
    Q_INVOKABLE void toggleAnonymousMode();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void refreshActiveSession(bool forceReload = false);

    // Populates in-memory auth state without touching KWallet or disk config (for unit tests).
    void setTestSessionState(const QString &label,
                             const AccountSecrets &secrets,
                             const QString &cookieJarPath = QString());

    void mergeResponseCookies(const QList<QNetworkCookie> &cookies);
    void notifyServerLoggedOut();

    QString authorizationHeader(const QString &origin = QStringLiteral("https://music.youtube.com")) const;

    static QString computeSapisidHash(const QString &sapisid,
                                      const QString &origin = QStringLiteral("https://music.youtube.com"),
                                      qint64 timestampSeconds = -1);
    static QString computeAuthorizationHeader(const QString &sapisid,
                                              const QString &sapisid1p,
                                              const QString &sapisid3p,
                                              const QString &origin = QStringLiteral("https://music.youtube.com"),
                                              qint64 timestampSeconds = -1);
    static AccountSecrets parseImportedHeaders(const QString &rawInput);
    static QString formatNetscapeCookieJar(const QString &cookieHeader);
    static QVariantList detectBrowsersInHome(const QString &homeDir);
    static QString formatFriendlyBrowserError(const QString &rawError, const QString &browserName);
    static QPair<QString, QString> inferBrowserSource(const QString &label, const QVariantList &detectedBrowsers);
    static QString mergeCookieHeader(const QString &existingCookieHeader, const QList<QNetworkCookie> &incoming);

signals:
    void beforeAnonymousModeEntered();
    void authStateChanged();
    void detectedBrowsersChanged();
    void busyChanged();
    void authError(const QString &message);
    void signInSucceeded();
    void sessionExpiredNotice(const QString &message);

private:
    void loadAccountsMetadata();
    void saveAccountsMetadata() const;
    void loadSecretsForAccount(const QString &accountId);
    void writeSecretsForAccount(const QString &accountId, const AccountSecrets &secrets);
    void deleteSecretsForAccount(const QString &accountId);
    void updateRuntimeCookieJar();
    void removeRuntimeCookieJar();
    void saveNewAccount(const QString &label,
                        const AccountSecrets &secrets,
                        const QString &browserId = QString(),
                        const QString &profilePath = QString());
    void setBusy(bool busy, const QString &message = QString());
    AccountInfo *findAccount(const QString &accountId);
    const AccountInfo *findAccount(const QString &accountId) const;
    void refreshActiveAccountFromBrowser(bool fetchWebMeta, bool forceNotify, bool isStartupSync = false);
    void finishStartupInit();

    QList<AccountInfo> m_accounts;
    QString m_activeAccountId;
    AccountSecrets m_activeSecrets;
    QString m_cookieJarPath;
    QString m_lastError;
    QVariantList m_detectedBrowsers;
    QProcess *m_browserProcess = nullptr;
    QProcess *m_refreshProcess = nullptr;
    bool m_busy = false;
    bool m_initializing = false;
    bool m_anonymousMode = false;
    qint64 m_lastAutoRecoveryEpoch = 0;
    QString m_busyMessage;
};

} // namespace KytMusic
