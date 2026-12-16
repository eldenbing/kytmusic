#include "AppController.h"
#include "WindowCornerMask.h"

#include "auth/AuthManager.h"
#include "cache/ArtworkCache.h"
#include "cache/CacheDatabase.h"
#include "desktop/DesktopIntegration.h"
#include "desktop/MprisController.h"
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
#include <KDBusService>
#include <KIconTheme>
#include <KLocalizedQmlContext>
#include <KLocalizedString>
#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QIcon>
#include <QPixmapCache>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <clocale>
#include <memory>

int main(int argc, char *argv[])
{
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QQuickWindow::setDefaultAlphaBuffer(true);

    QApplication app(argc, argv);
    QPixmapCache::setCacheLimit(12288);

    // libmpv requires C numeric locale for floating-point option/filter parsing
    std::setlocale(LC_NUMERIC, "C");

    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kytmusic"));
    KIconTheme::initTheme();

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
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

    std::unique_ptr<KDBusService> service;
    if (QDBusConnection::sessionBus().isConnected()) {
        service = std::make_unique<KDBusService>(KDBusService::Unique);
    }

    auto *cacheDb = new KytMusic::CacheDatabase();
    cacheDb->initialize();

    auto *authManager = new KytMusic::AuthManager(&app);

    auto *artworkCache = new KytMusic::ArtworkCache(cacheDb, &app);
    auto *innertubeClient = new KytMusic::InnertubeClient(authManager, &app);
    auto *streamResolver = new KytMusic::StreamResolver(authManager, &app);
    auto *mpvController = new KytMusic::MpvController(&app);
    mpvController->initialize();

    auto *queueManager = new KytMusic::QueueManager(cacheDb, &app);
    auto *playbackController = new KytMusic::PlaybackController(
        queueManager, streamResolver, mpvController, innertubeClient, artworkCache, cacheDb, authManager, &app);
    auto *appController = new KytMusic::AppController(
        authManager, cacheDb, artworkCache, innertubeClient, streamResolver, mpvController, queueManager, playbackController, &app);

    auto *mpris = new KytMusic::MprisController(playbackController, queueManager, mpvController, &app);
    mpris->registerOnDBus();

    auto *tray = new KytMusic::TrayController(playbackController, mpvController, &app);
    tray->initialize();
    app.setQuitOnLastWindowClosed(!KytMusicSettings::self()->closeToTray());
    QObject::connect(KytMusicSettings::self(), &KytMusicSettings::CloseToTrayChanged, &app, [&app]() {
        app.setQuitOnLastWindowClosed(!KytMusicSettings::self()->closeToTray());
    });

    auto *desktop = new KytMusic::DesktopIntegration(playbackController, mpvController, &app);
    desktop->initializeShortcuts();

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
    ctx->setContextProperty(QStringLiteral("desktopIntegration"), desktop);
    ctx->setContextProperty(QStringLiteral("ytmSettings"), KytMusicSettings::self());
    ctx->setContextProperty(QStringLiteral("initialUseSystemWindowFrame"), KytMusicSettings::self()->useSystemWindowFrame());

    engine.loadFromModule(QStringLiteral("org.kde.kytmusic"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        delete cacheDb;
        return 1;
    }

    auto *mainWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());

    desktop->setWindowActiveProvider([mainWindow]() {
        return mainWindow && mainWindow->isVisible() && mainWindow->isActive();
    });

    auto toggleWindow = [mainWindow]() {
        if (!mainWindow) {
            return;
        }
        if (mainWindow->isVisible()) {
            mainWindow->hide();
        } else {
            mainWindow->show();
            mainWindow->raise();
            mainWindow->requestActivate();
        }
    };

    auto showAndRaise = [mainWindow]() {
        if (!mainWindow) {
            return;
        }
        mainWindow->show();
        mainWindow->raise();
        mainWindow->requestActivate();
    };

    QObject::connect(tray, &KytMusic::TrayController::toggleWindowRequested, &app, toggleWindow);
    QObject::connect(desktop, &KytMusic::DesktopIntegration::toggleWindowRequested, &app, toggleWindow);
    QObject::connect(mpris, &KytMusic::MprisController::raiseRequested, &app, showAndRaise);
    QObject::connect(mpris, &KytMusic::MprisController::openUriRequested, appController, &KytMusic::AppController::handleOpenUri);

    auto quitCleanly = [&app, authManager, queueManager, mpvController]() {
        if (!authManager->isAnonymousMode()) {
            queueManager->saveState(mpvController->position());
        }
        app.quit();
    };
    QObject::connect(tray, &KytMusic::TrayController::quitRequested, &app, quitCleanly);
    QObject::connect(mpris, &KytMusic::MprisController::quitRequested, &app, quitCleanly);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [authManager, queueManager, mpvController]() {
        if (!authManager->isAnonymousMode()) {
            queueManager->saveState(mpvController->position());
        }
    });

    if (service) {
        QObject::connect(service.get(), &KDBusService::activateRequested, &app,
                         [showAndRaise, appController](const QStringList &args, const QString &) {
                             showAndRaise();
                             if (args.size() > 1) {
                                 appController->handleOpenUri(args.at(1));
                             }
                         });
    }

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
