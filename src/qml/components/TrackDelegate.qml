import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

Item {
    id: root

    required property int trackIndex
    required property var trackData
    property bool showRemoveFromPlaylist: false
    property bool showDragHandle: false
    property int dragSourceIndex: -1
    property int dragTargetIndex: -1
    property bool isActiveTrack: false

    readonly property bool isRowHovered: rowHover.hovered && Theme.hoveredTrackDelegate === root
    readonly property string downloadStatus: (downloadManager.revision >= 0 && (trackData.videoId || "").length > 0)
                                             ? downloadManager.statusFor(trackData.videoId)
                                             : ""
    readonly property double downloadProgress: (downloadManager.revision >= 0 && (trackData.videoId || "").length > 0)
                                               ? downloadManager.progressFor(trackData.videoId)
                                               : 0.0

    signal playRequested(int index)
    signal playNextRequested(var track)
    signal enqueueRequested(var track)
    signal startRadioRequested(var track)
    signal switchVersionRequested(var track)
    signal addToPlaylistRequested(var track)
    signal removeFromPlaylistRequested(int index)
    signal openArtistRequested(string browseId)
    signal openAlbumRequested(string browseId)
    signal toggleLikeRequested(var track)
    signal copyLinkRequested(string videoId)
    signal dragHandlePressed(int index)
    signal dragHandleMoved(real localY)
    signal dragHandleReleased()
    signal dragHandleCanceled()

    implicitHeight: Math.max(Theme.trackRowHeight, rowContent.implicitHeight + Theme.px(12))

    Binding {
        target: root
        property: "width"
        value: root.ListView.view ? root.ListView.view.width : root.width
        when: root.ListView.view !== null
    }

    HoverHandler {
        id: rowHover
        onHoveredChanged: {
            if (hovered) {
                Theme.hoveredTrackDelegate = root
            } else if (Theme.hoveredTrackDelegate === root) {
                Theme.hoveredTrackDelegate = null
            }
        }
    }

    onVisibleChanged: {
        if (!visible && Theme.hoveredTrackDelegate === root) {
            Theme.hoveredTrackDelegate = null
        }
    }

    Component.onDestruction: {
        if (Theme.hoveredTrackDelegate === root) {
            Theme.hoveredTrackDelegate = null
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusNav
        opacity: (root.dragSourceIndex === root.trackIndex && root.dragSourceIndex >= 0) ? 0.55 : 1.0
        color: root.isActiveTrack
               ? Theme.accentSubtle
               : (root.isRowHovered ? Theme.hoverOverlay : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.durFast } }
    }

    Rectangle {
        visible: root.dragSourceIndex >= 0
                 && root.dragTargetIndex === root.trackIndex
                 && root.dragSourceIndex !== root.dragTargetIndex
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: root.dragTargetIndex < root.dragSourceIndex ? parent.top : undefined
        anchors.bottom: root.dragTargetIndex > root.dragSourceIndex ? parent.bottom : undefined
        height: 2
        radius: 1
        color: Theme.accent
        z: 5
    }

    function openContextMenu() {
        menuLoader.active = true
        if (menuLoader.item) {
            const fn = menuLoader.item["popup"]
            if (typeof fn === "function") {
                fn.call(menuLoader.item)
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        z: 0
        hoverEnabled: false
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: function(mouse) {
            if (mouse.button === Qt.RightButton) {
                root.openContextMenu()
            } else {
                root.playRequested(root.trackIndex)
            }
        }
    }

    RowLayout {
        id: rowContent
        anchors.fill: parent
        anchors.leftMargin: Theme.px(10)
        anchors.rightMargin: Theme.px(10)
        anchors.topMargin: Theme.px(6)
        anchors.bottomMargin: Theme.px(6)
        z: 1
        spacing: Theme.px(12)

        Item {
            visible: root.showDragHandle
            Layout.preferredWidth: Theme.px(22)
            Layout.preferredHeight: Theme.px(32)
            Layout.alignment: Qt.AlignVCenter

            Kirigami.Icon {
                anchors.centerIn: parent
                width: Theme.iconSm
                height: Theme.iconSm
                source: "drag-surface"
                color: dragGripMouse.containsMouse || dragGripMouse.pressed ? Theme.textPrimary : Theme.textMuted
            }

            MouseArea {
                id: dragGripMouse
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                onPressed: root.dragHandlePressed(root.trackIndex)
                onPositionChanged: function(mouse) {
                    if (pressed && root.ListView.view) {
                        const pt = dragGripMouse.mapToItem(root.ListView.view.contentItem, mouse.x, mouse.y)
                        root.dragHandleMoved(pt.y)
                    }
                }
                onReleased: root.dragHandleReleased()
                onCanceled: root.dragHandleCanceled()
            }
        }

        Item {
            Layout.preferredWidth: Theme.px(26)
            Layout.preferredHeight: Theme.px(26)
            Layout.alignment: Qt.AlignVCenter

            Controls.Label {
                anchors.centerIn: parent
                text: root.trackIndex + 1
                color: Theme.textMuted
                font.pixelSize: Theme.fontSm
                visible: !root.isRowHovered && !root.isActiveTrack
            }

            Kirigami.Icon {
                anchors.centerIn: parent
                width: Theme.iconMd
                height: Theme.iconMd
                source: "media-playback-start"
                color: root.isActiveTrack ? Theme.accent : Theme.textPrimary
                visible: root.isRowHovered || root.isActiveTrack
            }
        }

        RoundedImage {
            Layout.preferredWidth: Theme.trackThumbSize
            Layout.preferredHeight: Theme.trackThumbSize
            Layout.minimumWidth: Theme.trackThumbSize
            Layout.minimumHeight: Theme.trackThumbSize
            Layout.alignment: Qt.AlignVCenter
            radius: Theme.radiusControl
            maxDecodeSize: 96
            placeholderColor: Theme.bgElevated
            source: root.trackData.imageSource
                    || (root.trackData.thumbnailUrl ? appController.artworkUrlFor(root.trackData.thumbnailUrl) : "")
            fallbackIcon: "media-optical"
            fallbackIconSize: Theme.iconLg
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Controls.Label {
                    Layout.fillWidth: true
                    text: root.trackData.title || ""
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                    color: root.isActiveTrack ? Theme.accent : Theme.textPrimary
                    elide: Text.ElideRight
                }

                Rectangle {
                    visible: root.trackData.isExplicit === true
                    radius: Theme.radiusControl
                    color: Theme.glassElevated
                    implicitWidth: explicitLbl.implicitWidth + 10
                    implicitHeight: explicitLbl.implicitHeight + 2

                    Controls.Label {
                        id: explicitLbl
                        anchors.centerIn: parent
                        text: "E"
                        color: Theme.textSecondary
                        font.weight: Font.Bold
                        font.pixelSize: Theme.px(10)
                    }
                }

                Rectangle {
                    visible: root.downloadStatus === "completed"
                             || root.downloadStatus === "downloading"
                             || root.downloadStatus === "queued"
                    Layout.alignment: Qt.AlignVCenter
                    radius: Theme.radiusPill
                    color: root.downloadStatus === "completed" ? Theme.accentSubtle : Theme.glassElevated
                    implicitWidth: dlBadgeRow.implicitWidth + Theme.px(10)
                    implicitHeight: Theme.px(18)

                    RowLayout {
                        id: dlBadgeRow
                        anchors.centerIn: parent
                        spacing: 3

                        Kirigami.Icon {
                            source: "download"
                            Layout.preferredWidth: Theme.px(11)
                            Layout.preferredHeight: Theme.px(11)
                            color: root.downloadStatus === "completed" ? Theme.accent : Theme.textSecondary
                        }

                        Controls.Label {
                            visible: root.downloadStatus === "downloading" || root.downloadStatus === "queued"
                            text: root.downloadStatus === "queued"
                                  ? i18n("Queued")
                                  : (Math.round(root.downloadProgress * 100) + "%")
                            color: Theme.textSecondary
                            font.pixelSize: Theme.px(9)
                            font.weight: Font.DemiBold
                        }
                    }

                    Controls.ToolTip.text: root.downloadStatus === "completed"
                                           ? i18n("Downloaded for offline playback")
                                           : i18n("Downloading…")
                    Controls.ToolTip.visible: false
                }
            }

            Controls.Label {
                Layout.fillWidth: true
                text: {
                    const artist = root.trackData.artistDisplay || ""
                    const album = root.trackData.albumTitle || ""
                    if (artist.length > 0 && album.length > 0) return artist + " • " + album
                    return artist.length > 0 ? artist : album
                }
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSm
                elide: Text.ElideRight
            }
        }

        Controls.ToolButton {
            id: rowLikeBtn
            flat: true
            hoverEnabled: true
            padding: 0
            implicitWidth: Theme.px(30)
            implicitHeight: Theme.px(30)
            focusPolicy: Qt.NoFocus
            Accessible.name: root.trackData.likeStatus === "LIKE" ? i18n("Remove like") : i18n("Like")
            Controls.ToolTip.text: root.trackData.likeStatus === "LIKE" ? i18n("Remove like") : i18n("Like")
            Controls.ToolTip.visible: hovered
            opacity: (root.isRowHovered || hovered || root.trackData.likeStatus === "LIKE") ? 1.0 : 0.45
            onClicked: root.toggleLikeRequested(root.trackData)

            background: Rectangle {
                radius: Theme.radiusPill
                color: rowLikeBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.durFast } }
            }
            contentItem: Item {
                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Theme.iconMd
                    height: Theme.iconMd
                    source: root.trackData.likeStatus === "LIKE" ? "rating" : "rating-unrated"
                    color: root.trackData.likeStatus === "LIKE" ? Theme.accent : Theme.textSecondary
                }
            }
        }

        Controls.Label {
            Layout.preferredWidth: Theme.px(50)
            Layout.alignment: Qt.AlignVCenter
            horizontalAlignment: Text.AlignRight
            text: root.trackData.durationText || ""
            visible: text.length > 0
            color: Theme.textMuted
            font.pixelSize: Theme.fontSm
        }

        Controls.ToolButton {
            id: rowMenuBtn
            flat: true
            hoverEnabled: true
            padding: 0
            implicitWidth: Theme.px(30)
            implicitHeight: Theme.px(30)
            focusPolicy: Qt.NoFocus
            Accessible.name: i18n("More options")
            onClicked: root.openContextMenu()

            background: Rectangle {
                radius: Theme.radiusPill
                color: rowMenuBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.durFast } }
            }
            contentItem: Item {
                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Theme.iconMd
                    height: Theme.iconMd
                    source: "overflow-menu"
                    color: rowMenuBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                }
            }
        }
    }

    Loader {
        id: menuLoader
        active: false
        sourceComponent: contextMenuComponent
    }

    Component {
        id: contextMenuComponent

        Controls.Menu {
            id: contextMenu

            Controls.MenuItem {
                text: i18n("Play")
                icon.name: "media-playback-start"
                onTriggered: root.playRequested(root.trackIndex)
            }
            Controls.MenuItem {
                text: i18n("Play Next")
                icon.name: "media-seek-forward"
                onTriggered: root.playNextRequested(root.trackData)
            }
            Controls.MenuItem {
                text: i18n("Add to Queue")
                icon.name: "list-add"
                onTriggered: root.enqueueRequested(root.trackData)
            }
            Controls.MenuItem {
                text: i18n("Start Radio")
                icon.name: "media-playlist-shuffle"
                onTriggered: root.startRadioRequested(root.trackData)
            }
            Controls.MenuItem {
                text: i18n("Switch Version…")
                icon.name: "view-refresh"
                onTriggered: root.switchVersionRequested(root.trackData)
            }
            Controls.MenuItem {
                text: root.downloadStatus === "completed"
                      ? i18n("Remove Download")
                      : ((root.downloadStatus === "downloading" || root.downloadStatus === "queued")
                         ? i18n("Cancel Download")
                         : i18n("Download for Offline"))
                icon.name: root.downloadStatus === "completed" || root.downloadStatus === "downloading" || root.downloadStatus === "queued"
                           ? "edit-delete"
                           : "download"
                onTriggered: {
                    if (root.downloadStatus === "completed"
                            || root.downloadStatus === "downloading"
                            || root.downloadStatus === "queued") {
                        downloadManager.removeDownload(root.trackData.videoId || "")
                    } else {
                        downloadManager.downloadTrack(root.trackData)
                    }
                }
            }
            Controls.MenuSeparator {}
            Controls.MenuItem {
                text: i18n("Add to Playlist…")
                icon.name: "playlist-add"
                enabled: authManager.signedIn
                onTriggered: root.addToPlaylistRequested(root.trackData)
            }
            Controls.MenuItem {
                visible: root.showRemoveFromPlaylist && (root.trackData.setVideoId || "").length > 0
                text: i18n("Remove from Playlist")
                icon.name: "list-remove"
                onTriggered: root.removeFromPlaylistRequested(root.trackIndex)
            }
            Controls.MenuItem {
                visible: (root.trackData.albumBrowseId || "").length > 0
                text: i18n("Go to Album")
                icon.name: "media-optical"
                onTriggered: root.openAlbumRequested(root.trackData.albumBrowseId)
            }
            Controls.MenuItem {
                visible: (root.trackData.primaryArtistBrowseId || "").length > 0
                text: i18n("Go to Artist")
                icon.name: "view-media-artist"
                onTriggered: root.openArtistRequested(root.trackData.primaryArtistBrowseId)
            }
            Controls.MenuSeparator {}
            Controls.MenuItem {
                text: i18n("Copy YouTube Music Link")
                icon.name: "edit-copy"
                onTriggered: root.copyLinkRequested(root.trackData.videoId)
            }
        }
    }
}
