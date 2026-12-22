#include "AppController.h"
#include "WindowCornerMask.h"

#include "auth/AuthManager.h"
#include "cache/ArtworkCache.h"
#include "cache/CacheDatabase.h"
#include "cache/DownloadManager.h"
#include "desktop/DesktopIntegration.h"
#include "desktop/DiscordRpcController.h"
#ifndef Q_OS_WIN
#include "desktop/MprisController.h"
#endif
#include "desktop/Scrobbler.h"
#include "desktop/TrayController.h"
#include "kytmusic.h"
#include "models/LyricsModel.h"
#include "models/QueueModel.h"
#include "models/ShelfListModel.h"
#include "models/TrackListModel.h"
#include "player/MpvController.h"
#include "player/PlaybackController.h"
#include "player/QueueManager.h"
#include "player/StreamResolver.h"
#include "ytm/InnertubeClient.h"

#include <KAboutData>
#include <KIconTheme>
#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <QApplication>
#include <QCommandLineParser>
#include <QEvent>
#include <QIcon>
#include <QMouseEvent>
#include <QPixmapCache>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <clocale>

#ifdef Q_OS_WIN
#include <QDir>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QResource>
#else
#include <KDBusService>
#include <QDBusConnection>
#include <memory>
#endif

namespace {

class WindowInputEventFilter final : public QObject
{
public:
    explicit WindowInputEventFilter(QQuickWindow *window)
        : QObject(window)
        , m_window(window)
    {
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_window && event->type() == QEvent::MouseButtonRelease) {
            const auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::BackButton || mouseEvent->button() == Qt::ForwardButton) {
                return true;
            }
        }
        if (watched == m_window && event->type() == QEvent::MouseButtonPress) {
            const auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::BackButton) {
                QMetaObject::invokeMethod(m_window, "handleMouseBack");
                return true;
            }
            if (mouseEvent->button() == Qt::ForwardButton) {
                QMetaObject::invokeMethod(m_window, "handleMouseForward");
                return true;
            }
            QQuickItem *focused = m_window ? m_window->activeFocusItem() : nullptr;
            if (focused && (focused->inherits("QQuickTextInput") || focused->inherits("QQuickTextEdit"))) {
                const QPointF scenePos = mouseEvent->scenePosition();
                QQuickItem *boundsItem = focused;
                if (QQuickItem *parent = focused->parentItem()) {
                    if (parent->inherits("QQuickTextField") || parent->inherits("QQuickTextArea")) {
                        boundsItem = parent;
                    }
                }
                if (!boundsItem->contains(boundsItem->mapFromScene(scenePos))) {
                    bool clickedOpenPopup = false;
                    if (QQuickItem *contentRoot = m_window->contentItem()) {
                        const auto overlayChildren = contentRoot->childItems();
                        for (QQuickItem *child : overlayChildren) {
                            if (child && child->inherits("QQuickOverlay")) {
                                const auto popupItems = child->childItems();
                                for (QQuickItem *popupItem : popupItems) {
                                    if (popupItem && popupItem->isVisible()
                                        && popupItem->width() > 0 && popupItem->height() > 0
                                        && popupItem->contains(popupItem->mapFromScene(scenePos))
                                        && !popupItem->isAncestorOf(focused)) {
                                        clickedOpenPopup = true;
                                        break;
                                    }
                                }
                                break;
                            }
                        }
                    }
                    if (!clickedOpenPopup) {
                        focused->setFocus(false);
                    }
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QQuickWindow *m_window = nullptr;
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QQuickWindow::setDefaultAlphaBuffer(true);

#ifdef Q_OS_WIN
    KIconTheme::initTheme();
#endif

    QApplication app(argc, argv);
    QPixmapCache::setCacheLimit(12288);

    // libmpv requires C numeric locale for floating-point option/filter parsing
    std::setlocale(LC_NUMERIC, "C");

    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kytmusic"));
#ifdef Q_OS_WIN
    {
        const QDir appDir(QCoreApplication::applicationDirPath());
        if (!QFileInfo::exists(QStringLiteral(":/icons/breeze/index.theme"))) {
            const QStringList rccCandidates{
                appDir.filePath(QStringLiteral("data/icontheme.rcc")),
                appDir.filePath(QStringLiteral("data/icons/breeze/breeze-icons.rcc")),
            };
            for (const QString &rccPath : rccCandidates) {
                if (QFileInfo::exists(rccPath)
                    && QResource::registerResource(rccPath, QStringLiteral("/icons/breeze"))) {
                    break;
                }
            }
        }
        if (!QFileInfo::exists(QStringLiteral(":/icons/breeze-dark/index.theme"))) {
            const QString darkRcc = appDir.filePath(QStringLiteral("data/icons/breeze-dark/breeze-icons-dark.rcc"));
            if (QFileInfo::exists(darkRcc)) {
                QResource::registerResource(darkRcc, QStringLiteral("/icons/breeze-dark"));
            }
        }

        QStringList searchPaths = QIcon::themeSearchPaths();
        if (!searchPaths.contains(QStringLiteral(":/icons"))) {
            searchPaths.prepend(QStringLiteral(":/icons"));
        }
        const QString bundledIconsDir = appDir.filePath(QStringLiteral("data/icons"));
        if (QFileInfo::exists(bundledIconsDir) && !searchPaths.contains(bundledIconsDir)) {
            searchPaths.prepend(bundledIconsDir);
        }
        QIcon::setThemeSearchPaths(searchPaths);

        const bool hasDark = QFileInfo::exists(QStringLiteral(":/icons/breeze-dark/index.theme"))
                             || QFileInfo::exists(appDir.filePath(QStringLiteral("data/icons/breeze-dark/index.theme")));
        QIcon::setFallbackThemeName(QStringLiteral("breeze"));
        QIcon::setThemeName(hasDark ? QStringLiteral("breeze-dark") : QStringLiteral("breeze"));
    }
#else
    KIconTheme::initTheme();
#endif

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
#ifdef Q_OS_WIN
        const QString appQmlStyle = QDir(QCoreApplication::applicationDirPath())
                                        .filePath(QStringLiteral("qml/org/kde/desktop/qmldir"));
        const QString sysQmlStyle = QDir(QLibraryInfo::path(QLibraryInfo::QmlImportsPath))
                                        .filePath(QStringLiteral("org/kde/desktop/qmldir"));
        if (QFileInfo::exists(appQmlStyle) || QFileInfo::exists(sysQmlStyle)) {
            QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
            QQuickStyle::setFallbackStyle(QStringLiteral("Fusion"));
        } else {
            QQuickStyle::setStyle(QStringLiteral("Fusion"));
        }
#else
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
#endif
    }

    KAboutData aboutData(
        QStringLiteral("kytmusic"),
        i18n("KytMusic"),
        QStringLiteral("0.1.0"),
        i18n("Native KDE Plasma 6 YouTube Music client"),
        KAboutLicense::GPL_V3,
        i18n("Copyright (C) 2026 KytMusic Contributors"));
    aboutData.setOrganizationDomain("kde.org");
    aboutData.setDesktopFileName(QStringLiteral("org.kde.kytmusic"));
    KAboutData::setApplicationData(aboutData);

    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("org.kde.kytmusic"),
                                       QIcon(QStringLiteral(":/qt/qml/org/kde/kytmusic/data/icons/org.kde.kytmusic.svg"))));

    QCommandLineParser parser;
    aboutData.setupCommandLine(&parser);
    parser.addPositionalArgument(QStringLiteral("url"), i18n("Optional YouTube Music URL to open"), QStringLiteral("[url]"));
    parser.process(app);
    aboutData.processCommandLine(&parser);

#ifdef Q_OS_WIN
    const QString instanceServerName = QStringLiteral("org.kde.kytmusic.singleinstance");
    {
        QLocalSocket probe;
        probe.connectToServer(instanceServerName, QIODevice::WriteOnly);
        if (probe.waitForConnected(250)) {
            const QStringList args = parser.positionalArguments();
            const QByteArray payload = (args.isEmpty() ? QString() : args.first()).toUtf8() + '\n';
            probe.write(payload);
            probe.flush();
            probe.waitForBytesWritten(300);
            probe.disconnectFromServer();
            return 0;
        }
    }
    QLocalServer::removeServer(instanceServerName);
    auto *instanceServer = new QLocalServer(&app);
    instanceServer->listen(instanceServerName);
#else
    std::unique_ptr<KDBusService> service;
    if (QDBusConnection::sessionBus().isConnected()) {
        service = std::make_unique<KDBusService>(KDBusService::Unique);
    }
#endif

    auto *cacheDb = new KytMusic::CacheDatabase();
    cacheDb->initialize();

    auto *authManager = new KytMusic::AuthManager(&app);

    auto *artworkCache = new KytMusic::ArtworkCache(cacheDb, &app);
    auto *innertubeClient = new KytMusic::InnertubeClient(authManager, &app);
    auto *streamResolver = new KytMusic::StreamResolver(authManager, &app);
    auto *mpvController = new KytMusic::MpvController(&app);
    mpvController->initialize();

    auto *queueManager = new KytMusic::QueueManager(cacheDb, &app);
    auto *downloadManager = new KytMusic::DownloadManager(cacheDb, authManager, artworkCache, &app);
    auto *playbackController = new KytMusic::PlaybackController(
        queueManager, streamResolver, mpvController, innertubeClient, artworkCache, cacheDb, authManager, &app);
    playbackController->setDownloadManager(downloadManager);
    auto *appController = new KytMusic::AppController(
        authManager, cacheDb, artworkCache, innertubeClient, streamResolver, mpvController, queueManager, playbackController, &app);
    appController->setDownloadManager(downloadManager);

#ifndef Q_OS_WIN
    auto *mpris = new KytMusic::MprisController(playbackController, queueManager, mpvController, &app);
    mpris->registerOnDBus();
#endif

    auto *tray = new KytMusic::TrayController(playbackController, mpvController, &app);
    tray->initialize();
    app.setQuitOnLastWindowClosed(!KytMusicSettings::self()->closeToTray());
    QObject::connect(KytMusicSettings::self(), &KytMusicSettings::CloseToTrayChanged, &app, [&app]() {
        app.setQuitOnLastWindowClosed(!KytMusicSettings::self()->closeToTray());
    });

    auto *desktop = new KytMusic::DesktopIntegration(playbackController, mpvController, &app);
#ifdef Q_OS_WIN
    desktop->setTrayController(tray);
#endif
    desktop->initializeShortcuts();

    auto *discordRpc = new KytMusic::DiscordRpcController(playbackController, mpvController, authManager, &app);
    discordRpc->start();

    auto *scrobbler = new KytMusic::Scrobbler(playbackController, authManager, &app);
    scrobbler->loadSecrets();

    qmlRegisterUncreatableType<KytMusic::MpvController>("org.kde.kytmusic", 1, 0, "MpvController",
                                                        QStringLiteral("Enums only"));
    qmlRegisterUncreatableType<KytMusic::QueueManager>("org.kde.kytmusic", 1, 0, "QueueManager",
                                                       QStringLiteral("Enums only"));
    qmlRegisterUncreatableType<KytMusic::TrackListModel>("org.kde.kytmusic", 1, 0, "TrackListModel",
                                                         QStringLiteral("Managed in C++"));
    qmlRegisterUncreatableType<KytMusic::ShelfListModel>("org.kde.kytmusic", 1, 0, "ShelfListModel",
                                                         QStringLiteral("Managed in C++"));
    qmlRegisterUncreatableType<KytMusic::QueueModel>("org.kde.kytmusic", 1, 0, "QueueModel",
                                                     QStringLiteral("Managed in C++"));
    qmlRegisterUncreatableType<KytMusic::LyricsModel>("org.kde.kytmusic", 1, 0, "LyricsModel",
                                                      QStringLiteral("Managed in C++"));
    KytMusic::WindowCornerMask::registerQmlType();

    QQmlApplicationEngine engine;
    KLocalization::setupLocalizedContext(&engine);
    engine.addImageProvider(QStringLiteral("artwork"), new KytMusic::ArtworkImageProvider(artworkCache));

    auto *ctx = engine.rootContext();
    ctx->setContextProperty(QStringLiteral("appController"), appController);
    ctx->setContextProperty(QStringLiteral("authManager"), authManager);
    ctx->setContextProperty(QStringLiteral("mpvController"), mpvController);
    ctx->setContextProperty(QStringLiteral("queueManager"), queueManager);
    ctx->setContextProperty(QStringLiteral("playbackController"), playbackController);
    ctx->setContextProperty(QStringLiteral("downloadManager"), downloadManager);
    ctx->setContextProperty(QStringLiteral("desktopIntegration"), desktop);
    ctx->setContextProperty(QStringLiteral("discordRpc"), discordRpc);
    ctx->setContextProperty(QStringLiteral("scrobbler"), scrobbler);
    ctx->setContextProperty(QStringLiteral("ytmSettings"), KytMusicSettings::self());
    ctx->setContextProperty(QStringLiteral("initialUseSystemWindowFrame"), KytMusicSettings::self()->useSystemWindowFrame());

    engine.loadFromModule(QStringLiteral("org.kde.kytmusic"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        delete cacheDb;
        return 1;
    }

    auto *mainWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (mainWindow) {
        mainWindow->installEventFilter(new WindowInputEventFilter(mainWindow));
    }

    desktop->setWindowActiveProvider([mainWindow]() {
        return mainWindow && mainWindow->isVisible() && mainWindow->isActive();
    });

    auto toggleWindow = [mainWindow]() {
        if (!mainWindow) {
            return;
        }
        if (mainWindow->isVisible() && !(mainWindow->windowState() & Qt::WindowMinimized)) {
            mainWindow->hide();
        } else {
            if (mainWindow->windowState() & Qt::WindowMinimized) {
                mainWindow->showNormal();
            } else {
                mainWindow->show();
            }
            mainWindow->raise();
            mainWindow->requestActivate();
        }
    };

    auto showAndRaise = [mainWindow]() {
        if (!mainWindow) {
            return;
        }
        if (mainWindow->windowState() & Qt::WindowMinimized) {
            mainWindow->showNormal();
        } else {
            mainWindow->show();
        }
        mainWindow->raise();
        mainWindow->requestActivate();
    };

    QObject::connect(tray, &KytMusic::TrayController::toggleWindowRequested, &app, toggleWindow);
    QObject::connect(desktop, &KytMusic::DesktopIntegration::toggleWindowRequested, &app, toggleWindow);
#ifndef Q_OS_WIN
    QObject::connect(mpris, &KytMusic::MprisController::raiseRequested, &app, showAndRaise);
    QObject::connect(mpris, &KytMusic::MprisController::openUriRequested, appController, &KytMusic::AppController::handleOpenUri);
#endif

    auto quitCleanly = [&app, authManager, queueManager, mpvController, discordRpc]() {
        discordRpc->clearPresence();
        if (!authManager->isAnonymousMode()) {
            queueManager->saveState(mpvController->position());
        }
        app.quit();
    };
    QObject::connect(tray, &KytMusic::TrayController::quitRequested, &app, quitCleanly);
#ifndef Q_OS_WIN
    QObject::connect(mpris, &KytMusic::MprisController::quitRequested, &app, quitCleanly);
#endif
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [authManager, queueManager, mpvController, discordRpc]() {
        discordRpc->clearPresence();
        if (!authManager->isAnonymousMode()) {
            queueManager->saveState(mpvController->position());
        }
    });

#ifdef Q_OS_WIN
    QObject::connect(instanceServer, &QLocalServer::newConnection, &app, [instanceServer, showAndRaise, appController]() {
        while (QLocalSocket *client = instanceServer->nextPendingConnection()) {
            QObject::connect(client, &QLocalSocket::readyRead, client, [client, showAndRaise, appController]() {
                const QString uri = QString::fromUtf8(client->readAll()).trimmed();
                showAndRaise();
                if (!uri.isEmpty()) {
                    appController->handleOpenUri(uri);
                }
            });
            QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
        }
    });
#else
    if (service) {
        QObject::connect(service.get(), &KDBusService::activateRequested, &app,
                         [showAndRaise, appController](const QStringList &args, const QString &) {
                             showAndRaise();
                             if (args.size() > 1) {
                                 appController->handleOpenUri(args.at(1));
                             }
                         });
    }
#endif

    authManager->initialize();
    appController->startup();

    const QStringList posArgs = parser.positionalArguments();
    if (!posArgs.isEmpty()) {
        appController->handleOpenUri(posArgs.first());
    }

    const int exitCode = app.exec();
    delete cacheDb;
    return exitCode;
}
