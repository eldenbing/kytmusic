import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Kirigami.ScrollablePage {
    id: root

    readonly property string sectionTitle: {
        switch (appController.activeLibraryTab) {
        case 0: return i18n("Liked Songs")
        case 1: return i18n("Playlists")
        case 2: return i18n("Albums")
        case 3: return i18n("Artists")
        case 4: return i18n("History")
        case 5: return i18n("Uploads")
        default: return i18n("Library")
        }
    }

    title: root.sectionTitle
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0

    background: Rectangle { color: Theme.bgCanvas }

    signal openBrowse(string browseId, string params)
    signal openAuthDialog()
    signal addTrackToPlaylist(var track)
    signal switchVersion(var track)

    function openCreatePlaylistDialog() {
        createPlaylistDialog.open()
    }

    actions: [
        Kirigami.Action {
            text: i18n("New Playlist")
            icon.name: "list-add"
            enabled: authManager.signedIn
            onTriggered: createPlaylistDialog.open()
        },
        Kirigami.Action {
            text: i18n("Refresh")
            icon.name: "view-refresh"
            onTriggered: appController.loadLibraryTab(appController.activeLibraryTab)
        }
    ]

    ListView {
        id: libraryList
        clip: true
        topMargin: 16
        bottomMargin: 24
        spacing: 4
        cacheBuffer: 560
        model: appController.libraryTracksModel

        header: Item {
            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: libHeaderCol.implicitHeight
            height: implicitHeight

            ColumnLayout {
                id: libHeaderCol
                width: parent.width
                spacing: 20

                Kirigami.PlaceholderMessage {
                    Layout.fillWidth: true
                    Layout.margins: 48
                    visible: authManager.anonymousMode
                    icon.name: "view-private"
                    text: i18n("Anonymous Mode Active")
                    explanation: i18n("Your library and listening history are hidden and won't be saved while browsing anonymously.")
                    helpfulAction: Kirigami.Action {
                        text: authManager.hasSavedAccounts
                              ? i18n("Swap back to %1", authManager.savedAccountLabel)
                              : i18n("Exit Anonymous Mode")
                        icon.name: "system-switch-user"
                        onTriggered: authManager.setAnonymousMode(false)
                    }
                }

                Kirigami.PlaceholderMessage {
                    Layout.fillWidth: true
                    Layout.margins: 48
                    visible: !authManager.anonymousMode && !authManager.signedIn && appController.activeLibraryTab !== 4
                    icon.name: "user-identity"
                    text: i18n("Sign in to view your %1", root.sectionTitle)
                    explanation: i18n("Liked songs, playlists, saved albums, subscriptions, and uploads require an authenticated YouTube Music session.")
                    helpfulAction: Kirigami.Action {
                        text: i18n("Sign in…")
                        icon.name: "dialog-password"
                        onTriggered: root.openAuthDialog()
                    }
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    type: Kirigami.MessageType.Error
                    visible: appController.libraryError.length > 0
                    text: appController.libraryError
                }

                // Skeleton loading placeholders (lazy-instantiated only while loading)
                Loader {
                    id: libSkeletonLoader
                    active: appController.libraryLoading
                            && appController.libraryTracksModel.count === 0
                            && appController.libraryShelvesModel.count === 0
                    visible: active
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28

                    sourceComponent: ColumnLayout {
                        width: libSkeletonLoader.width
                        spacing: 10

                        // Track list skeleton
                        Repeater {
                            model: (appController.activeLibraryTab === 0 || appController.activeLibraryTab === 4 || appController.activeLibraryTab === 5) ? 8 : 0
                            delegate: RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                SkeletonBlock { Layout.preferredWidth: 26; Layout.preferredHeight: 14 }
                                SkeletonBlock { Layout.preferredWidth: 42; Layout.preferredHeight: 42; radius: Theme.radiusControl }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    SkeletonBlock { Layout.preferredWidth: 220; Layout.preferredHeight: 13 }
                                    SkeletonBlock { Layout.preferredWidth: 150; Layout.preferredHeight: 11 }
                                }
                                SkeletonBlock { Layout.preferredWidth: 40; Layout.preferredHeight: 12 }
                            }
                        }

                        // Card shelf skeleton
                        Repeater {
                            model: (appController.activeLibraryTab >= 1 && appController.activeLibraryTab <= 3) ? 2 : 0
                            delegate: ColumnLayout {
                                Layout.fillWidth: true
                                Layout.bottomMargin: 16
                                spacing: 14
                                SkeletonBlock { Layout.preferredWidth: 170; Layout.preferredHeight: 22 }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    clip: true
                                    Repeater {
                                        model: 6
                                        delegate: ColumnLayout {
                                            Layout.preferredWidth: 168
                                            Layout.minimumWidth: 168
                                            spacing: 8
                                            SkeletonBlock {
                                                Layout.preferredWidth: 168
                                                Layout.preferredHeight: 168
                                                radius: appController.activeLibraryTab === 3 ? 84 : Theme.radiusCard
                                            }
                                            SkeletonBlock { Layout.preferredWidth: 130; Layout.preferredHeight: 13 }
                                            SkeletonBlock { Layout.preferredWidth: 88; Layout.preferredHeight: 11 }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Repeater {
                    model: appController.libraryShelvesModel
                    delegate: ShelfCarousel {
                        Layout.fillWidth: true
                        onOpenBrowse: function(bId, p) { root.openBrowse(bId, p) }
                        onItemActivated: function(item) { appController.playShelfItem(item) }
                        onOpenTrackContextMenu: function(item) { appController.playNextFromMap(item) }
                    }
                }

                RowLayout {
                    visible: appController.libraryTracksModel.count > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    Layout.bottomMargin: 8
                    spacing: 8

                    Rectangle {
                        implicitWidth: libPlayRow.implicitWidth + Theme.px(24)
                        implicitHeight: Theme.px(34)
                        radius: Theme.radiusPill
                        color: libPlayMouse.containsMouse ? Theme.accentHover : Theme.accent

                        RowLayout {
                            id: libPlayRow
                            anchors.centerIn: parent
                            spacing: 6
                            Kirigami.Icon {
                                source: "media-playback-start"
                                Layout.preferredWidth: Theme.iconMd
                                Layout.preferredHeight: Theme.iconMd
                                color: Theme.onAccent
                            }
                            Controls.Label {
                                text: i18n("Play")
                                color: Theme.onAccent
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                            }
                        }

                        MouseArea {
                            id: libPlayMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.playLibraryAll(false)
                        }
                    }

                    Rectangle {
                        implicitWidth: libShufRow.implicitWidth + Theme.px(24)
                        implicitHeight: Theme.px(34)
                        radius: Theme.radiusPill
                        color: libShufMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }

                        RowLayout {
                            id: libShufRow
                            anchors.centerIn: parent
                            spacing: 6
                            Kirigami.Icon {
                                source: "media-playlist-shuffle"
                                Layout.preferredWidth: Theme.iconMd
                                Layout.preferredHeight: Theme.iconMd
                                color: Theme.textPrimary
                            }
                            Controls.Label {
                                text: i18n("Shuffle")
                                color: Theme.textPrimary
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.Medium
                            }
                        }

                        MouseArea {
                            id: libShufMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.playLibraryAll(true)
                        }
                    }

                    Controls.Label {
                        Layout.leftMargin: 6
                        text: i18np("%1 track", "%1 tracks", appController.libraryTracksModel.count)
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSm
                    }

                    Item { Layout.fillWidth: true }
                }
            }
        }

        delegate: Item {
            required property int index
            required property var trackMap

            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: trackDel.implicitHeight
            height: implicitHeight

            TrackDelegate {
                id: trackDel
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 28
                anchors.rightMargin: 28
                trackIndex: parent.index
                trackData: parent.trackMap
                isActiveTrack: playbackController.hasTrack
                               && playbackController.currentTrack.videoId === parent.trackMap.videoId

                onPlayRequested: function(idx) { appController.playTrackModelAt(appController.libraryTracksModel, idx) }
                onPlayNextRequested: function(t) { appController.playNextFromMap(t) }
                onEnqueueRequested: function(t) { appController.enqueueFromMap(t) }
                onStartRadioRequested: function(t) { playbackController.startRadio(t.videoId, t.playlistId || "") }
                onSwitchVersionRequested: function(t) { root.switchVersion(t) }
                onAddToPlaylistRequested: function(t) { root.addTrackToPlaylist(t) }
                onOpenArtistRequested: function(bId) { root.openBrowse(bId, "") }
                onOpenAlbumRequested: function(bId) { root.openBrowse(bId, "") }
                onToggleLikeRequested: function(t) {
                    const next = t.likeStatus === "LIKE" ? "INDIFFERENT" : "LIKE"
                    appController.rateTrack(t.videoId, next)
                }
                onCopyLinkRequested: function(vId) { appController.copyTrackLink(vId) }
            }
        }

        footer: Item {
            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: libFooterCol.implicitHeight
            height: implicitHeight

            ColumnLayout {
                id: libFooterCol
                width: parent.width
                spacing: 12

                Item {
                    Layout.preferredHeight: (appController.hasMoreLibrary || appController.libraryLoading) ? 12 : 0
                }

                Controls.Button {
                    visible: appController.hasMoreLibrary && !appController.libraryLoading
                    Layout.alignment: Qt.AlignHCenter
                    text: i18n("Load More")
                    onClicked: appController.loadMoreLibrary()
                }

                Controls.BusyIndicator {
                    visible: appController.libraryLoading
                             && (appController.libraryTracksModel.count > 0 || appController.libraryShelvesModel.count > 0)
                    running: visible && (!Window.window || Window.window.visible)
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }
    }

    Kirigami.Dialog {
        id: createPlaylistDialog
        title: i18n("Create Playlist")
        preferredWidth: 420
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel

        customFooterActions: [
            Kirigami.Action {
                text: i18n("Create")
                icon.name: "list-add"
                enabled: plNameField.text.trim().length > 0
                onTriggered: {
                    appController.createPlaylist(plNameField.text, plDescField.text, plPrivacyBox.currentText)
                    plNameField.text = ""
                    plDescField.text = ""
                    createPlaylistDialog.close()
                }
            }
        ]

        ColumnLayout {
            spacing: Kirigami.Units.mediumSpacing
            Controls.TextField {
                id: plNameField
                Layout.fillWidth: true
                placeholderText: i18n("Playlist title")
            }
            Controls.TextField {
                id: plDescField
                Layout.fillWidth: true
                placeholderText: i18n("Description (optional)")
            }
            Controls.ComboBox {
                id: plPrivacyBox
                Layout.fillWidth: true
                model: ["PRIVATE", "UNLISTED", "PUBLIC"]
            }
        }
    }
}
