cmake_minimum_required(VERSION 3.24)
project(kytmusic VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTING "Build unit and integration tests" ON)

find_package(ECM 6.0.0 QUIET NO_MODULE)
if(ECM_FOUND)
    set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
    include(KDEInstallDirs)
    include(KDECMakeSettings)
    include(FeatureSummary)
else()
    include(GNUInstallDirs)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)
    set(CMAKE_AUTOUIC ON)
    set(KDE_INSTALL_BINDIR "${CMAKE_INSTALL_BINDIR}")
    set(KDE_INSTALL_APPDIR "${CMAKE_INSTALL_DATADIR}/applications")
    set(KDE_INSTALL_METAINFODIR "${CMAKE_INSTALL_DATADIR}/metainfo")
    set(KDE_INSTALL_ICONDIR "${CMAKE_INSTALL_DATADIR}/icons")
    set(KDE_INSTALL_KNOTIFYRCDIR "${CMAKE_INSTALL_DATADIR}/knotifications6")
endif()

set(KYTMUSIC_QT_COMPONENTS
    Core
    Gui
    Quick
    QuickControls2
    ShaderTools
    Network
    Sql
    Widgets
)
if(NOT WIN32)
    list(APPEND KYTMUSIC_QT_COMPONENTS DBus)
endif()

find_package(Qt6 6.6 REQUIRED COMPONENTS ${KYTMUSIC_QT_COMPONENTS})
if(BUILD_TESTING)
    find_package(Qt6 6.6 REQUIRED COMPONENTS Test)
endif()

qt_standard_project_setup(REQUIRES 6.6)
qt_policy(SET QTP0004 NEW)

find_package(KF6Kirigami REQUIRED)
find_package(KF6I18n REQUIRED)
find_package(KF6CoreAddons REQUIRED)
find_package(KF6Config REQUIRED)
find_package(KF6IconThemes REQUIRED)
if(NOT WIN32)
    find_package(KF6StatusNotifierItem REQUIRED)
    find_package(KF6Notifications REQUIRED)
    find_package(KF6GlobalAccel REQUIRED)
    find_package(KF6DBusAddons REQUIRED)
endif()

find_package(Qt6Keychain REQUIRED)
if(NOT WIN32)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
    set(KYTMUSIC_MPV_TARGET PkgConfig::MPV)
else()
    find_path(MPV_INCLUDE_DIR NAMES mpv/client.h REQUIRED)
    find_library(MPV_LIBRARY NAMES mpv libmpv mpv-2 libmpv-2 REQUIRED)
    add_library(KytMusic::mpv UNKNOWN IMPORTED)
    set_target_properties(KytMusic::mpv PROPERTIES
        IMPORTED_LOCATION "${MPV_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${MPV_INCLUDE_DIR}"
    )
    set(KYTMUSIC_MPV_TARGET KytMusic::mpv)
endif()

add_library(kytmusic_core STATIC
    src/app/AppController.cpp
    src/app/AppController.h
    src/app/WindowCornerMask.cpp
    src/app/WindowCornerMask.h
    src/auth/AuthManager.cpp
    src/auth/AuthManager.h
    src/cache/ArtworkCache.cpp
    src/cache/ArtworkCache.h
    src/cache/CacheDatabase.cpp
    src/cache/CacheDatabase.h
    src/cache/DownloadManager.cpp
    src/cache/DownloadManager.h
    src/desktop/DesktopIntegration.cpp
    src/desktop/DesktopIntegration.h
    src/desktop/DiscordRpcController.cpp
    src/desktop/DiscordRpcController.h
#ifndef Q_OS_WIN
#endif
    src/desktop/Scrobbler.cpp
    src/desktop/Scrobbler.h
    src/desktop/TrayController.cpp
    src/desktop/TrayController.h
    src/models/LyricsModel.cpp
    src/models/LyricsModel.h
    src/models/QueueModel.cpp
    src/models/QueueModel.h
    src/models/ShelfListModel.cpp
    src/models/ShelfListModel.h
    src/models/TrackListModel.cpp
    src/models/TrackListModel.h
    src/player/MpvController.cpp
    src/player/MpvController.h
    src/player/PlaybackController.cpp
    src/player/PlaybackController.h
    src/player/QueueManager.cpp
    src/player/QueueManager.h
    src/player/StreamResolver.cpp
    src/player/StreamResolver.h
    src/ytm/DiscoveryHelper.cpp
    src/ytm/DiscoveryHelper.h
    src/ytm/InnertubeClient.cpp
    src/ytm/InnertubeClient.h
    src/ytm/InnertubeParser.cpp
    src/ytm/InnertubeParser.h
    src/ytm/LyricsParser.cpp
    src/ytm/LyricsParser.h
    src/ytm/YtmTypes.cpp
    src/ytm/YtmTypes.h
)

kconfig_target_kcfg_file(kytmusic_core
    FILE ${CMAKE_CURRENT_SOURCE_DIR}/src/app/kytmusic.kcfg
    CLASS_NAME KytMusicSettings
    MUTATORS
    SINGLETON
    NOTIFIERS
    GENERATE_PROPERTIES
    GENERATE_MOC
)

target_include_directories(kytmusic_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_BINARY_DIR}
)

target_compile_options(kytmusic_core PRIVATE -Wall -Wextra)

target_link_libraries(kytmusic_core
    PUBLIC
        Qt6::Core
        Qt6::Gui
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Network
        Qt6::Sql
        Qt6::Widgets
        KF6::Kirigami
        KF6::I18n
        KF6::I18nQml
        KF6::CoreAddons
        KF6::ConfigCore
        KF6::ConfigGui
        KF6::IconThemes
        Qt6Keychain::Qt6Keychain
        ${KYTMUSIC_MPV_TARGET}
)

if(NOT WIN32)
    target_sources(kytmusic_core PRIVATE
        src/desktop/MprisController.cpp
        src/desktop/MprisController.h
    )
    target_link_libraries(kytmusic_core
        PUBLIC
            Qt6::DBus
            KF6::StatusNotifierItem
            KF6::Notifications
            KF6::GlobalAccel
            KF6::DBusAddons
    )
endif()

add_executable(kytmusic
    src/app/main.cpp
)

target_compile_options(kytmusic PRIVATE -Wall -Wextra)

set_source_files_properties(src/qml/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(kytmusic
    URI org.kde.kytmusic
    VERSION 1.0
    QML_FILES
        src/qml/Theme.qml
        src/qml/Main.qml
        src/qml/HomePage.qml
        src/qml/SearchPage.qml
        src/qml/DiscoverPage.qml
        src/qml/StatsPage.qml
        src/qml/LibraryPage.qml
        src/qml/DetailPage.qml
        src/qml/SettingsPage.qml
        src/qml/PlayerBar.qml
        src/qml/NowPlayingSheet.qml
        src/qml/MiniPlayerView.qml
        src/qml/components/RoundedImage.qml
        src/qml/components/SkeletonBlock.qml
        src/qml/components/SectionHeader.qml
        src/qml/components/HeaderBar.qml
        src/qml/components/ShelfCarousel.qml
        src/qml/components/MediaCard.qml
        src/qml/components/TrackDelegate.qml
        src/qml/dialogs/AuthDialog.qml
        src/qml/dialogs/EqualizerDialog.qml
        src/qml/dialogs/LikedTriageDialog.qml
        src/qml/dialogs/PlaylistPickerDialog.qml
        src/qml/dialogs/ShortcutsDialog.qml
        src/qml/dialogs/SwitchVersionDialog.qml
    RESOURCES
        data/icons/org.kde.kytmusic.svg
)

qt_add_shaders(kytmusic "kytmusic_shaders"
    BATCHABLE
    PREFIX "/qt/qml/org/kde/kytmusic/shaders"
    BASE "src/qml/shaders"
    FILES
        "src/qml/shaders/rounded.frag"
        "src/qml/shaders/cornercutout.vert"
        "src/qml/shaders/cornercutout.frag"
)

target_link_libraries(kytmusic PRIVATE kytmusic_core)
if(WIN32)
    set_target_properties(kytmusic PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

install(TARGETS kytmusic RUNTIME DESTINATION ${KDE_INSTALL_BINDIR})
if(NOT WIN32)
    if(IS_ABSOLUTE "${KDE_INSTALL_BINDIR}")
        set(KYTMUSIC_EXEC_PATH "${KDE_INSTALL_BINDIR}/kytmusic")
    else()
        set(KYTMUSIC_EXEC_PATH "${CMAKE_INSTALL_PREFIX}/${KDE_INSTALL_BINDIR}/kytmusic")
    endif()
    configure_file(data/org.kde.kytmusic.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/org.kde.kytmusic.desktop @ONLY)

    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.kytmusic.desktop DESTINATION ${KDE_INSTALL_APPDIR})
    install(FILES data/org.kde.kytmusic.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
    install(FILES data/icons/org.kde.kytmusic.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps)
    install(FILES data/kytmusic.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR})
endif()

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()

if(ECM_FOUND)
    feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
endif()
