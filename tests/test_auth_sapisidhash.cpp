#include "auth/AuthManager.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QNetworkCookie>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace KytMusic;

class TestAuthSapisidHash : public QObject
{
    Q_OBJECT

private slots:
    void testSapisidHashCalculation()
    {
        const qint64 ts = 1700000000;
        const QString sapisid = QStringLiteral("test_sapisid_secret");
        const QString origin = QStringLiteral("https://music.youtube.com");

        const QString expectedDigest = QString::fromLatin1(
            QCryptographicHash::hash("1700000000 test_sapisid_secret https://music.youtube.com",
                                     QCryptographicHash::Sha1)
                .toHex());
        const QString expected = QStringLiteral("SAPISIDHASH 1700000000_%1").arg(expectedDigest);

        QCOMPARE(AuthManager::computeSapisidHash(sapisid, origin, ts), expected);
    }

    void testHeaderAndCurlImport()
    {
        const QString headers = QStringLiteral(
            "Origin: https://music.youtube.com\n"
            "X-Goog-AuthUser: 1\n"
            "X-Goog-PageId: 10998877\n"
            "Cookie: PREF=tz=Europe.Warsaw; SAPISID=abc123xyz; SID=sidval\n");

        const AccountSecrets parsed = AuthManager::parseImportedHeaders(headers);
        QCOMPARE(parsed.sapisid, QStringLiteral("abc123xyz"));
        QCOMPARE(parsed.authUser, QStringLiteral("1"));
        QCOMPARE(parsed.pageId, QStringLiteral("10998877"));
        QVERIFY(parsed.cookieHeader.contains(QStringLiteral("SID=sidval")));

        const QString curlInput = QStringLiteral(
            "curl 'https://music.youtube.com/youtubei/v1/browse' "
            "-H 'X-Goog-AuthUser: 2' "
            "-b '__Secure-3PAPISID=sec999; HSID=h1'");
        const AccountSecrets curlParsed = AuthManager::parseImportedHeaders(curlInput);
        QCOMPARE(curlParsed.sapisid, QStringLiteral("sec999"));
        QCOMPARE(curlParsed.authUser, QStringLiteral("2"));

        const QString jar = AuthManager::formatNetscapeCookieJar(QStringLiteral("__Secure-3PAPISID=sec999; PREF=f6=8"));
        QVERIFY(jar.contains(QStringLiteral("# Netscape HTTP Cookie File")));
        QVERIFY(jar.contains(QStringLiteral(".youtube.com\tTRUE\t/\tTRUE")));
        QVERIFY(!jar.contains(QStringLiteral(".music.youtube.com")));
        QVERIFY(jar.contains(QStringLiteral("__Secure-3PAPISID\tsec999")));
    }

    void testBrowserProfileDetection()
    {
        QTemporaryDir tempHome;
        QVERIFY(tempHome.isValid());
        const QDir home(tempHome.path());
        QVERIFY(home.mkpath(QStringLiteral(".config/BraveSoftware/Brave-Browser/Default/Network")));
        QFile braveCookies(home.filePath(QStringLiteral(".config/BraveSoftware/Brave-Browser/Default/Network/Cookies")));
        QVERIFY(braveCookies.open(QIODevice::WriteOnly));
        braveCookies.close();

        // Empty Chrome dir (no Cookies file) should NOT be detected
        QVERIFY(home.mkpath(QStringLiteral(".config/google-chrome")));

        QVERIFY(home.mkpath(QStringLiteral(".var/app/org.mozilla.firefox/.mozilla/firefox")));
        QFile ffProfiles(home.filePath(QStringLiteral(".var/app/org.mozilla.firefox/.mozilla/firefox/profiles.ini")));
        QVERIFY(ffProfiles.open(QIODevice::WriteOnly));
        ffProfiles.close();

        const QVariantList detected = AuthManager::detectBrowsersInHome(tempHome.path());
        QCOMPARE(detected.size(), 2);

        QCOMPARE(detected.at(0).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("firefox"));
        QCOMPARE(detected.at(0).toMap().value(QStringLiteral("displayName")).toString(), QStringLiteral("Firefox (Flatpak)"));
        QVERIFY(!detected.at(0).toMap().value(QStringLiteral("profilePath")).toString().isEmpty());

        QCOMPARE(detected.at(1).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("brave"));
        QCOMPARE(detected.at(1).toMap().value(QStringLiteral("displayName")).toString(), QStringLiteral("Brave"));
        QVERIFY(detected.at(1).toMap().value(QStringLiteral("profilePath")).toString().isEmpty());
    }

    void testMultiSchemeAuthorizationHeader()
    {
        const QString hdr = AuthManager::computeAuthorizationHeader(
            QString(),
            QStringLiteral("secret1p"),
            QStringLiteral("secret3p"),
            QStringLiteral("https://music.youtube.com"),
            1700000000);
        QVERIFY(hdr.contains(QStringLiteral("SAPISIDHASH 1700000000_")));
        QVERIFY(hdr.contains(QStringLiteral("SAPISID1PHASH 1700000000_")));
        QVERIFY(hdr.contains(QStringLiteral("SAPISID3PHASH 1700000000_")));
    }

    void testFriendlyBrowserErrors()
    {
        const QString locked = AuthManager::formatFriendlyBrowserError(
            QStringLiteral("sqlite3.OperationalError: database is locked"), QStringLiteral("Brave"));
        QVERIFY(locked.contains(QStringLiteral("Close Brave completely")));
        QVERIFY(!locked.contains(QStringLiteral("sqlite3")));

        const QString keyring = AuthManager::formatFriendlyBrowserError(
            QStringLiteral("Failed to unlock secretstorage keyring"), QStringLiteral("Google Chrome"));
        QVERIFY(keyring.contains(QStringLiteral("keyring/KWallet")));

        const QString notSignedIn = AuthManager::formatFriendlyBrowserError(
            QStringLiteral("not signed in"), QStringLiteral("Firefox"));
        QVERIFY(notSignedIn.contains(QStringLiteral("aren't signed in to YouTube Music in Firefox")));
    }

    void testInferBrowserSource()
    {
        const QVariantList detected{
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("firefox")},
                {QStringLiteral("displayName"), QStringLiteral("Firefox (Flatpak)")},
                {QStringLiteral("profilePath"), QStringLiteral("/home/user/.var/app/org.mozilla.firefox/.mozilla/firefox")},
            },
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("brave")},
                {QStringLiteral("displayName"), QStringLiteral("Brave")},
                {QStringLiteral("profilePath"), QString()},
            },
        };

        const auto brave = AuthManager::inferBrowserSource(QStringLiteral("Brave"), detected);
        QCOMPARE(brave.first, QStringLiteral("brave"));
        QVERIFY(brave.second.isEmpty());

        const auto brave2 = AuthManager::inferBrowserSource(QStringLiteral("Brave (Account 2)"), detected);
        QCOMPARE(brave2.first, QStringLiteral("brave"));

        const auto ff = AuthManager::inferBrowserSource(QStringLiteral("Firefox (Flatpak)"), detected);
        QCOMPARE(ff.first, QStringLiteral("firefox"));
        QCOMPARE(ff.second, QStringLiteral("/home/user/.var/app/org.mozilla.firefox/.mozilla/firefox"));

        const auto manual = AuthManager::inferBrowserSource(QStringLiteral("Manual Account"), detected);
        QVERIFY(manual.first.isEmpty());
    }

    void testMergeCookieHeader()
    {
        const QString initial = QStringLiteral("SAPISID=s1; __Secure-3PSIDCC=old_cc; LOGIN_INFO=li1; OLD_COOKIE=val");

        QNetworkCookie rotCc("__Secure-3PSIDCC", "new_cc");
        rotCc.setDomain(QStringLiteral(".youtube.com"));

        QNetworkCookie newTs("__Secure-3PSIDTS", "fresh_ts");
        newTs.setDomain(QStringLiteral("music.youtube.com"));

        QNetworkCookie otherDomain("OTHER", "ignore_me");
        otherDomain.setDomain(QStringLiteral("accounts.google.com"));

        QNetworkCookie expired("OLD_COOKIE", "");
        expired.setDomain(QStringLiteral(".youtube.com"));
        expired.setExpirationDate(QDateTime::currentDateTimeUtc().addDays(-1));

        const QString merged = AuthManager::mergeCookieHeader(initial, {rotCc, newTs, otherDomain, expired});
        QVERIFY(merged.contains(QStringLiteral("SAPISID=s1")));
        QVERIFY(merged.contains(QStringLiteral("LOGIN_INFO=li1")));
        QVERIFY(merged.contains(QStringLiteral("__Secure-3PSIDCC=new_cc")));
        QVERIFY(!merged.contains(QStringLiteral("old_cc")));
        QVERIFY(merged.contains(QStringLiteral("__Secure-3PSIDTS=fresh_ts")));
        QVERIFY(!merged.contains(QStringLiteral("OTHER=ignore_me")));
        QVERIFY(!merged.contains(QStringLiteral("OLD_COOKIE")));
    }

    void testAnonymousModeToggleAndIsolation()
    {
        AuthManager auth;
        AccountSecrets secrets;
        secrets.cookieHeader = QStringLiteral("SAPISID=s1; SID=sid_val; __Secure-3PAPISID=sec3");
        secrets.sapisid = QStringLiteral("s1");
        secrets.sapisid3p = QStringLiteral("sec3");
        secrets.authUser = QStringLiteral("2");
        secrets.pageId = QStringLiteral("page_42");
        secrets.visitorData = QStringLiteral("visitor_xyz");
        secrets.clientVersion = QStringLiteral("1.20261206.14.00");

        auth.setTestSessionState(QStringLiteral("Brave"), secrets, QStringLiteral("/tmp/kytmusic-test-jar.txt"));
        QVERIFY(auth.isSignedIn());
        QVERIFY(!auth.isAnonymousMode());
        QVERIFY(auth.hasSavedAccounts());
        QCOMPARE(auth.savedAccountLabel(), QStringLiteral("Brave"));
        QCOMPARE(auth.activeAccountLabel(), QStringLiteral("Brave"));
        QVERIFY(!auth.authorizationHeader().isEmpty());
        QCOMPARE(auth.cookieJarPath(), QStringLiteral("/tmp/kytmusic-test-jar.txt"));

        QSignalSpy beforeAnonSpy(&auth, &AuthManager::beforeAnonymousModeEntered);
        QSignalSpy authStateSpy(&auth, &AuthManager::authStateChanged);

        auth.toggleAnonymousMode();
        QCOMPARE(beforeAnonSpy.count(), 1);
        QCOMPARE(authStateSpy.count(), 1);
        QVERIFY(auth.isAnonymousMode());
        QVERIFY(!auth.isSignedIn());
        QVERIFY(auth.hasSavedAccounts());
        QCOMPARE(auth.savedAccountLabel(), QStringLiteral("Brave"));
        QCOMPARE(auth.activeAccountLabel(), QStringLiteral("Anonymous"));
        QVERIFY(auth.activeAccountId().isEmpty());
        QVERIFY(auth.cookieHeader().isEmpty());
        QVERIFY(auth.sapisid().isEmpty());
        QVERIFY(auth.activePageId().isEmpty());
        QVERIFY(auth.visitorData().isEmpty());
        QVERIFY(auth.cookieJarPath().isEmpty());
        QVERIFY(auth.authorizationHeader().isEmpty());
        QCOMPARE(auth.accountsVariant().size(), 1);
        QCOMPARE(auth.accountsVariant().first().toMap().value(QStringLiteral("active")).toBool(), false);

        auth.toggleAnonymousMode();
        QCOMPARE(authStateSpy.count(), 2);
        QVERIFY(!auth.isAnonymousMode());
        QVERIFY(auth.isSignedIn());
        QCOMPARE(auth.activeAccountLabel(), QStringLiteral("Brave"));
        QCOMPARE(auth.cookieHeader(), secrets.cookieHeader);
        QCOMPARE(auth.visitorData(), secrets.visitorData);
        QCOMPARE(auth.cookieJarPath(), QStringLiteral("/tmp/kytmusic-test-jar.txt"));
        QVERIFY(!auth.authorizationHeader().isEmpty());
        QCOMPARE(auth.accountsVariant().first().toMap().value(QStringLiteral("active")).toBool(), true);
    }
};

QTEST_MAIN(TestAuthSapisidHash)
#include "test_auth_sapisidhash.moc"
