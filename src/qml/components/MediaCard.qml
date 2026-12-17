import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

Controls.ItemDelegate {
    id: root

    required property var itemData
    signal clickedItem(var item)

    readonly property bool isArtist: itemData.kind === "artist"
    readonly property bool isMood: itemData.kind === "mood"
    readonly property bool isAlbumCard: itemData.kind === "album"
                                        || ((itemData.browseId || "").startsWith("MPRE"))
                                        || ((itemData.browseId || "").startsWith("OLAK"))
    readonly property bool isPlaylistCard: itemData.kind === "playlist"
                                           || ((itemData.browseId || "").startsWith("VL"))
                                           || (!isAlbumCard && (itemData.playlistId || "").length > 0
                                               && itemData.kind !== "track"
                                               && itemData.kind !== "artist")

    implicitWidth: Theme.cardWidth
    implicitHeight: isMood ? Theme.moodCardHeight : Theme.cardHeight
    width: implicitWidth
    height: implicitHeight
    padding: 0
    hoverEnabled: true

    background: Item {}

    onClicked: root.clickedItem(root.itemData)

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: {
            if (!root.isMood && ((root.itemData.browseId || "").length > 0 || (root.itemData.videoId || "").length > 0)) {
                cardMenuLoader.active = true
                if (cardMenuLoader.item) {
                    cardMenuLoader.item.popup()
                }
            }
        }
    }

    Loader {
        id: cardMenuLoader
        active: false
        sourceComponent: Controls.Menu {
            readonly property string cardBrowseId: root.itemData.browseId || ""
            readonly property string cardPlaylistId: root.itemData.playlistId || ""
            readonly property bool pinned: (appController.pinnedPlaylists.length >= 0)
                                           && appController.isPlaylistPinned(cardBrowseId.length > 0
                                                                             ? cardBrowseId
                                                                             : (cardPlaylistId.length > 0 ? ("VL" + cardPlaylistId) : ""))
            readonly property bool albumSaved: (appController.savedAlbumsRevision >= 0)
                                               && appController.isAlbumSaved(cardBrowseId)

            Controls.MenuItem {
                text: root.itemData.kind === "track" ? i18n("Play") : i18n("Open")
                icon.name: root.itemData.kind === "track" ? "media-playback-start" : "document-open"
                onTriggered: root.clickedItem(root.itemData)
            }

            Controls.MenuItem {
                visible: root.isAlbumCard && !authManager.anonymousMode
                height: visible ? implicitHeight : 0
                text: albumSaved ? i18n("Remove from Albums") : i18n("Save to Albums")
                icon.name: albumSaved ? "bookmark-remove" : "bookmark-new"
                onTriggered: appController.toggleSaveAlbum(root.itemData)
            }

            Controls.MenuItem {
                visible: root.isPlaylistCard && !authManager.anonymousMode
                height: visible ? implicitHeight : 0
                text: pinned ? i18n("Unpin from Sidebar") : i18n("Pin to Sidebar")
                icon.name: pinned ? "window-unpin" : "pin"
                onTriggered: appController.togglePinPlaylist(root.itemData)
            }

            Controls.MenuItem {
                text: i18n("Copy Link")
                icon.name: "edit-copy"
                onTriggered: {
                    if (root.itemData.kind === "track" && (root.itemData.videoId || "").length > 0) {
                        appController.copyTrackLink(root.itemData.videoId)
                    } else {
                        appController.copyBrowseLink(cardBrowseId, cardPlaylistId)
                    }
                }
            }
        }
    }

    contentItem: Item {
        // Mood / Genre Card
        Rectangle {
            visible: root.isMood
            anchors.fill: parent
            anchors.margins: 2
            radius: Theme.radiusNav
            color: (root.hovered || root.down) ? Theme.bgCardHover : Theme.bgSurface

            Behavior on color { ColorAnimation { duration: Theme.durFast } }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 12
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 3
                    Layout.preferredHeight: 24
                    radius: 2
                    color: Theme.accent
                }

                Controls.Label {
                    Layout.fillWidth: true
                    text: root.itemData.title || ""
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Standard Poster / Square / Artist Card
        ColumnLayout {
            visible: !root.isMood
            anchors.fill: parent
            anchors.margins: 4
            spacing: 8

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: width
                Layout.minimumHeight: width

                Kirigami.ShadowedRectangle {
                    id: artFrame
                    anchors.fill: parent
                    radius: root.isArtist ? width / 2 : Theme.radiusCard
                    color: Theme.bgCard
                    shadow.size: root.hovered ? Theme.px(22) : Theme.px(12)
                    shadow.yOffset: root.hovered ? Theme.px(8) : Theme.px(4)
                    shadow.color: Theme.shadowColor

                    Behavior on shadow.size { NumberAnimation { duration: Theme.durFast; easing.type: Theme.easeStandard } }

                    RoundedImage {
                        anchors.fill: parent
                        source: root.itemData.imageSource || ""
                        radius: root.isArtist ? width / 2 : Theme.radiusCard
                        maxDecodeSize: 256
                        hoverZoom: true
                        forceZoom: root.hovered
                        placeholderColor: Theme.bgSurface
                        fallbackIcon: root.isArtist ? "view-media-artist" : "media-optical"
                        fallbackIconSize: 38
                    }

                    // Bottom-right gradient vignette behind Play button on hover
                    Rectangle {
                        visible: !root.isArtist
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 68
                        radius: Theme.radiusCard
                        opacity: root.hovered ? 0.65 : 0.0
                        Behavior on opacity { NumberAnimation { duration: Theme.durFast } }

                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "transparent" }
                            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.85) }
                        }
                    }

                    // Circular Play badge with subtle drop shadow
                    Kirigami.ShadowedRectangle {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 10
                        width: Theme.px(38)
                        height: Theme.px(38)
                        radius: width / 2
                        color: Theme.accent
                        shadow.size: Theme.px(12)
                        shadow.yOffset: Theme.px(3)
                        shadow.color: Theme.shadowColor
                        opacity: root.hovered ? 0.98 : 0.0
                        scale: root.hovered ? 1.0 : 0.82
                        Behavior on opacity { NumberAnimation { duration: Theme.durFast; easing.type: Theme.easeStandard } }
                        Behavior on scale { NumberAnimation { duration: Theme.durFast; easing.type: Theme.easeStandard } }

                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconLg
                            height: Theme.iconLg
                            source: "media-playback-start"
                            color: Theme.onAccent
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 5

                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.itemData.title || ""
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        maximumLineCount: 1
                        horizontalAlignment: root.isArtist ? Text.AlignHCenter : Text.AlignLeft
                    }

                    Rectangle {
                        visible: root.itemData.isExplicit === true
                        Layout.alignment: Qt.AlignVCenter
                        radius: Theme.radiusControl
                        color: Theme.glassElevated
                        implicitWidth: cardExplicitLbl.implicitWidth + 8
                        implicitHeight: cardExplicitLbl.implicitHeight + 2

                        Controls.Label {
                            id: cardExplicitLbl
                            anchors.centerIn: parent
                            text: "E"
                            color: Theme.textSecondary
                            font.weight: Font.Bold
                            font.pixelSize: Theme.px(10)
                        }
                    }
                }

                Controls.Label {
                    visible: (root.itemData.subtitle || "").length > 0
                    Layout.fillWidth: true
                    text: root.itemData.subtitle || ""
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSm
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    wrapMode: Text.WordWrap
                    horizontalAlignment: root.isArtist ? Text.AlignHCenter : Text.AlignLeft
                }
            }

            Item { Layout.fillHeight: true }
        }
    }
}
