import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Kirigami.ScrollablePage {
    id: root

    title: appController.detailHeader.title || i18n("Details")
    leftPadding: 0
    rightPadding: 0
    topPadding: 20
    bottomPadding: 28

    background: Rectangle { color: Theme.bgCanvas }

    signal openBrowse(string browseId, string params)
    signal addTrackToPlaylist(var track)
    signal switchVersion(var track)

    component HeroActionButton: Item {
        id: hBtn
        property string text: ""
        property string iconName: ""
        property bool primary: false
        property bool enabledBtn: true
        signal clicked()

        implicitWidth: hRow.implicitWidth + Theme.px(28)
        implicitHeight: Theme.px(36)
        opacity: enabledBtn ? 1.0 : 0.45

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusPill
            color: hBtn.primary
                   ? (hMouse.containsMouse && hBtn.enabledBtn ? Theme.accentHover : Theme.accent)
                   : (hMouse.containsMouse && hBtn.enabledBtn ? Theme.glassElevated : Theme.glassSurface)
            Behavior on color { ColorAnimation { duration: Theme.durFast } }
        }

        RowLayout {
            id: hRow
            anchors.centerIn: parent
            spacing: 6

            Kirigami.Icon {
                source: hBtn.iconName
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                color: hBtn.primary ? Theme.onAccent : Theme.textPrimary
                visible: hBtn.iconName.length > 0
            }

            Controls.Label {
                text: hBtn.text
                color: hBtn.primary ? Theme.onAccent : Theme.textPrimary
                font.pixelSize: Theme.fontBody
                font.weight: hBtn.primary ? Font.DemiBold : Font.Medium
            }
        }

        MouseArea {
            id: hMouse
            anchors.fill: parent
            enabled: hBtn.enabledBtn
            hoverEnabled: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: hBtn.clicked()
        }
    }

    ColumnLayout {
        spacing: 22

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            type: Kirigami.MessageType.Error
            visible: appController.detailError.length > 0
            text: appController.detailError
        }

        // Detail Skeleton Loading State
        ColumnLayout {
            visible: appController.detailLoading && (appController.detailHeader.title || "").length === 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 20

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 204
                radius: 16
                color: Theme.bgSurface
                border.width: Theme.isOled ? 1 : 0
                border.color: Theme.hairline

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 22
                    spacing: 24
                    SkeletonBlock { Layout.preferredWidth: 160; Layout.preferredHeight: 160; radius: Theme.radiusArtworkLg }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        SkeletonBlock { Layout.preferredWidth: 280; Layout.preferredHeight: 28 }
                        SkeletonBlock { Layout.preferredWidth: 180; Layout.preferredHeight: 14 }
                        SkeletonBlock { Layout.preferredWidth: 240; Layout.preferredHeight: 12 }
                        RowLayout {
                            spacing: 10
                            SkeletonBlock { Layout.preferredWidth: 90; Layout.preferredHeight: 36; radius: Theme.radiusPill }
                            SkeletonBlock { Layout.preferredWidth: 96; Layout.preferredHeight: 36; radius: Theme.radiusPill }
                            SkeletonBlock { Layout.preferredWidth: 88; Layout.preferredHeight: 36; radius: Theme.radiusPill }
                        }
                    }
                }
            }

            Repeater {
                model: 6
                delegate: RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    SkeletonBlock { Layout.preferredWidth: 26; Layout.preferredHeight: 14 }
                    SkeletonBlock { Layout.preferredWidth: 42; Layout.preferredHeight: 42; radius: Theme.radiusControl }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        SkeletonBlock { Layout.preferredWidth: 210; Layout.preferredHeight: 13 }
                        SkeletonBlock { Layout.preferredWidth: 140; Layout.preferredHeight: 11 }
                    }
                    SkeletonBlock { Layout.preferredWidth: 40; Layout.preferredHeight: 12 }
                }
            }
        }

        // Hero Detail Header Card
        Rectangle {
            id: heroCard
            visible: !appController.detailLoading && (appController.detailHeader.title || "").length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            implicitHeight: heroLayout.implicitHeight + 44
            radius: 16
            color: Theme.bgSurface
            border.width: Theme.isOled ? 1 : 0
            border.color: Theme.hairline

            readonly property bool hasHeroTint: Boolean(appController.detailHeader.dominantColor)
                                                && appController.detailHeader.dominantColor.a > 0
            property color heroTint: hasHeroTint
                                     ? Theme.safeAccentColor(appController.detailHeader.dominantColor, Theme.isDark)
                                     : Theme.bgSurface
            Behavior on heroTint { ColorAnimation { duration: 300; easing.type: Theme.easeStandard } }

            Rectangle {
                anchors.fill: parent
                radius: heroCard.radius
                opacity: heroCard.hasHeroTint ? 1.0 : 0.0
                Behavior on opacity { NumberAnimation { duration: 280; easing.type: Theme.easeStandard } }
                gradient: Gradient {
                    orientation: Gradient.Vertical
                    GradientStop {
                        position: 0.0
                        color: Theme.withAlpha(heroCard.heroTint, (Theme.isDark ? 0.20 : 0.11) * (Theme.isOled ? 0.5 : 1.0))
                    }
                    GradientStop {
                        position: 0.55
                        color: Theme.withAlpha(heroCard.heroTint, (Theme.isDark ? 0.06 : 0.03) * (Theme.isOled ? 0.5 : 1.0))
                    }
                    GradientStop { position: 1.0; color: "transparent" }
                }
            }

            RowLayout {
                id: heroLayout
                anchors.fill: parent
                anchors.margins: 22
                spacing: 24

                Kirigami.ShadowedRectangle {
                    Layout.preferredWidth: Theme.px(176)
                    Layout.preferredHeight: Theme.px(176)
                    Layout.minimumWidth: Theme.px(176)
                    Layout.minimumHeight: Theme.px(176)
                    Layout.alignment: Qt.AlignTop
                    radius: appController.detailHeader.isArtist ? width / 2 : Theme.radiusArtworkLg
                    color: Theme.bgElevated
                    shadow.size: Theme.px(32)
                    shadow.yOffset: Theme.px(10)
                    shadow.color: Theme.shadowColor

                    RoundedImage {
                        anchors.fill: parent
                        radius: appController.detailHeader.isArtist ? width / 2 : Theme.radiusArtworkLg
                        source: appController.detailHeader.imageSource || ""
                        fallbackIcon: appController.detailHeader.isArtist ? "view-media-artist" : "media-optical"
                        fallbackIconSize: Theme.px(42)
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Controls.Label {
                            Layout.fillWidth: true
                            text: appController.detailHeader.title || ""
                            color: Theme.textPrimary
                            font.pixelSize: Theme.fontDisplay
                            font.weight: Font.Bold
                            wrapMode: Text.WordWrap
                        }

                        Rectangle {
                            visible: appController.detailHeader.isExplicit === true
                            Layout.alignment: Qt.AlignVCenter
                            radius: Theme.radiusControl
                            color: Theme.glassElevated
                            implicitWidth: detailExplicitLbl.implicitWidth + 12
                            implicitHeight: detailExplicitLbl.implicitHeight + 4

                            Controls.Label {
                                id: detailExplicitLbl
                                anchors.centerIn: parent
                                text: "E"
                                color: Theme.textSecondary
                                font.weight: Font.Bold
                                font.pixelSize: Theme.px(11)
                            }
                        }
                    }

                    Controls.Label {
                        visible: (appController.detailHeader.subtitle || "").length > 0
                        Layout.fillWidth: true
                        text: appController.detailHeader.subtitle || ""
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSubhead
                        wrapMode: Text.WordWrap
                    }

                    Controls.Label {
                        visible: (appController.detailHeader.secondSubtitle || "").length > 0
                        Layout.fillWidth: true
                        text: appController.detailHeader.secondSubtitle || ""
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSm
                    }

                    Controls.Label {
                        visible: (appController.detailHeader.description || "").length > 0
                        Layout.fillWidth: true
                        text: appController.detailHeader.description || ""
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSm
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }

                    Item { Layout.preferredHeight: 4 }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 8

                        HeroActionButton {
                            primary: true
                            iconName: "media-playback-start"
                            text: i18n("Play")
                            enabledBtn: appController.detailTracksModel.count > 0
                                        || (appController.detailHeader.playlistId || "").length > 0
                            onClicked: appController.playDetailAll(false)
                        }

                        HeroActionButton {
                            iconName: "media-playlist-shuffle"
                            text: i18n("Shuffle")
                            enabledBtn: appController.detailTracksModel.count > 0
                            onClicked: appController.playDetailAll(true)
                        }

                        HeroActionButton {
                            iconName: "media-optical"
                            text: i18n("Radio")
                            enabledBtn: (appController.detailHeader.radioPlaylistId || "").length > 0
                                        || appController.detailTracksModel.count > 0
                            onClicked: appController.startDetailRadio()
                        }

                        HeroActionButton {
                            visible: (appController.detailHeader.subscribeChannelId || "").length > 0
                            iconName: appController.detailHeader.isSubscribed ? "checkmark" : "list-add"
                            text: appController.detailHeader.isSubscribed ? i18n("Subscribed") : i18n("Subscribe")
                            enabledBtn: authManager.signedIn
                            onClicked: appController.toggleDetailSubscribe()
                        }

                        HeroActionButton {
                            visible: appController.detailHeader.isEditable === true && authManager.signedIn
                            iconName: "edit-rename"
                            text: i18n("Rename")
                            onClicked: renameDialog.open()
                        }

                        HeroActionButton {
                            visible: appController.detailHeader.isEditable === true && authManager.signedIn
                            iconName: "edit-delete"
                            text: i18n("Delete")
                            onClicked: {
                                appController.deletePlaylist(appController.detailHeader.playlistId)
                                applicationWindow().pageStack.pop()
                            }
                        }
                    }
                }
            }
        }

        // Tracklist
        ColumnLayout {
            visible: appController.detailTracksModel.count > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 4

            Repeater {
                model: appController.detailTracksModel
                delegate: TrackDelegate {
                    required property int index
                    required property var trackMap

                    Layout.fillWidth: true
                    trackIndex: index
                    trackData: trackMap
                    showRemoveFromPlaylist: appController.detailHeader.isEditable === true
                    isActiveTrack: playbackController.hasTrack
                                   && playbackController.currentTrack.videoId === trackMap.videoId

                    onPlayRequested: function(idx) {
                        appController.playTrackModelAt(appController.detailTracksModel, idx,
                                                       appController.detailHeader.playlistId || "")
                    }
                    onPlayNextRequested: function(t) { appController.playNextFromMap(t) }
                    onEnqueueRequested: function(t) { appController.enqueueFromMap(t) }
                    onStartRadioRequested: function(t) { playbackController.startRadio(t.videoId, t.playlistId || "") }
                    onSwitchVersionRequested: function(t) { root.switchVersion(t) }
                    onAddToPlaylistRequested: function(t) { root.addTrackToPlaylist(t) }
                    onRemoveFromPlaylistRequested: function(idx) { appController.removeTrackFromDetailPlaylist(idx) }
                    onOpenArtistRequested: function(bId) { root.openBrowse(bId, "") }
                    onOpenAlbumRequested: function(bId) { root.openBrowse(bId, "") }
                    onToggleLikeRequested: function(t) {
                        const next = t.likeStatus === "LIKE" ? "INDIFFERENT" : "LIKE"
                        appController.rateTrack(t.videoId, next)
                    }
                    onCopyLinkRequested: function(vId) { appController.copyTrackLink(vId) }
                }
            }
        }

        // Sub-shelves (artist albums, singles, related artists, etc.)
        Repeater {
            model: appController.detailShelvesModel
            delegate: ShelfCarousel {
                Layout.fillWidth: true
                onOpenBrowse: function(bId, p) { root.openBrowse(bId, p) }
                onItemActivated: function(item) { appController.playShelfItem(item) }
                onOpenTrackContextMenu: function(item) { appController.playNextFromMap(item) }
            }
        }

        Controls.Button {
            visible: appController.hasMoreDetail && !appController.detailLoading
            Layout.alignment: Qt.AlignHCenter
            text: i18n("Load More")
            onClicked: appController.loadMoreDetail()
        }

        Controls.BusyIndicator {
            visible: appController.detailLoading && (appController.detailHeader.title || "").length > 0
            running: visible
            Layout.alignment: Qt.AlignHCenter
        }
    }

    Kirigami.Dialog {
        id: renameDialog
        title: i18n("Rename Playlist")
        preferredWidth: 380
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel

        customFooterActions: [
            Kirigami.Action {
                text: i18n("Save")
                icon.name: "dialog-ok-apply"
                enabled: renameField.text.trim().length > 0
                onTriggered: {
                    appController.renamePlaylist(appController.detailHeader.playlistId, renameField.text)
                    renameDialog.close()
                }
            }
        ]

        Controls.TextField {
            id: renameField
            Layout.fillWidth: true
            text: appController.detailHeader.title || ""
        }
    }
}
