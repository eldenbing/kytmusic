import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Kirigami.ScrollablePage {
    id: root
    objectName: "discoverPage"

    title: i18n("Discover")
    leftPadding: 0
    rightPadding: 0
    topPadding: 16
    bottomPadding: 28

    background: Rectangle { color: Theme.bgCanvas }

    signal openBrowse(string browseId, string params)
    signal addTrackToPlaylist(var track)
    signal switchVersion(var track)

    component DiscoverModeCard: Rectangle {
        id: card
        property string titleText: ""
        property string badgeText: ""
        property string descriptionText: ""
        property string buttonText: ""
        property string iconName: ""
        property bool primaryMode: false
        property bool loading: false
        property bool enabledBtn: true
        signal triggered()

        Layout.fillWidth: true
        implicitHeight: cardCol.implicitHeight + Theme.px(36)
        radius: 16
        color: Theme.bgSurface
        border.width: Theme.isOled ? 1 : 0
        border.color: Theme.hairline

        Rectangle {
            anchors.fill: parent
            radius: card.radius
            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop {
                    position: 0.0
                    color: card.primaryMode
                           ? Theme.withAlpha(Theme.accent, Theme.isDark ? 0.14 : 0.08)
                           : Theme.withAlpha(Theme.textPrimary, Theme.isDark ? 0.04 : 0.02)
                }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }

        ColumnLayout {
            id: cardCol
            anchors.fill: parent
            anchors.margins: Theme.px(20)
            spacing: Theme.px(12)

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.px(10)

                Rectangle {
                    width: Theme.px(38)
                    height: Theme.px(38)
                    radius: Theme.radiusNav
                    color: card.primaryMode ? Theme.accentSubtle : Theme.glassElevated

                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Theme.px(20)
                        height: Theme.px(20)
                        source: card.iconName
                        color: card.primaryMode ? Theme.accent : Theme.textPrimary
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Controls.Label {
                            text: card.titleText
                            color: Theme.textPrimary
                            font.pixelSize: Theme.fontHeading
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            radius: Theme.radiusPill
                            color: card.primaryMode ? Theme.accentSubtle : Theme.glassSurface
                            implicitWidth: badgeLbl.implicitWidth + Theme.px(14)
                            implicitHeight: Theme.px(22)

                            Controls.Label {
                                id: badgeLbl
                                anchors.centerIn: parent
                                text: card.badgeText
                                color: card.primaryMode ? Theme.accent : Theme.textSecondary
                                font.pixelSize: Theme.fontXs
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }

            Controls.Label {
                Layout.fillWidth: true
                text: card.descriptionText
                color: Theme.textSecondary
                font.pixelSize: Theme.fontBody
                wrapMode: Text.WordWrap
                lineHeight: 1.25
            }

            Item { Layout.fillHeight: true }

            Item {
                Layout.fillWidth: true
                implicitHeight: Theme.px(40)
                opacity: card.enabledBtn ? 1.0 : 0.55

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radiusPill
                    color: card.primaryMode
                           ? (btnMouse.containsMouse && card.enabledBtn ? Theme.accentHover : Theme.accent)
                           : (btnMouse.containsMouse && card.enabledBtn ? Theme.glassElevated : Theme.glassSurface)
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                RowLayout {
                    anchors.centerIn: parent
                    spacing: 8

                    Controls.BusyIndicator {
                        visible: card.loading
                        running: visible && (!Window.window || Window.window.visible)
                        Layout.preferredWidth: Theme.px(18)
                        Layout.preferredHeight: Theme.px(18)
                    }

                    Kirigami.Icon {
                        visible: !card.loading
                        source: card.iconName
                        Layout.preferredWidth: Theme.iconMd
                        Layout.preferredHeight: Theme.iconMd
                        color: card.primaryMode ? Theme.onAccent : Theme.textPrimary
                    }

                    Controls.Label {
                        text: card.loading ? i18n("Finding track…") : card.buttonText
                        color: card.primaryMode ? Theme.onAccent : Theme.textPrimary
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                    }
                }

                MouseArea {
                    id: btnMouse
                    anchors.fill: parent
                    enabled: card.enabledBtn && !appController.discoverLoading
                    hoverEnabled: true
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: card.triggered()
                }
            }
        }
    }

    ColumnLayout {
        spacing: 22

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 4

            Controls.Label {
                Layout.fillWidth: true
                text: i18n("Discover Something New")
                color: Theme.textPrimary
                font.pixelSize: Theme.fontDisplay
                font.weight: Font.Bold
            }

            Controls.Label {
                Layout.fillWidth: true
                text: i18n("Step outside playlists—roll completely unbiased global tracks or mine fresh unsaved songs matched to your taste.")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontBody
                wrapMode: Text.WordWrap
            }
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            columns: root.width >= Theme.px(740) ? 2 : 1
            columnSpacing: 16
            rowSpacing: 16

            DiscoverModeCard {
                titleText: i18n("100% Pure Random Song")
                badgeText: i18n("Zero Preferences")
                iconName: "roll"
                primaryMode: false
                loading: appController.discoverLoading && appController.discoverActiveMode === "pure"
                descriptionText: i18n("Completely ignores your listening history, liked songs, and YouTube Music profile. Searches anonymously across random genres and decades.")
                buttonText: i18n("Play Pure Random Track")
                onTriggered: appController.playPureRandomTrack()
            }

            DiscoverModeCard {
                titleText: i18n("Smart Discovery")
                badgeText: i18n("Taste · Unsaved Only")
                iconName: "compass"
                primaryMode: true
                loading: appController.discoverLoading && appController.discoverActiveMode === "smart"
                descriptionText: i18n("Picks a seed from your Liked Songs and history, pulls radio recommendations, and skips tracks already in your library or play history.")
                buttonText: i18n("Play Fresh Recommendation")
                onTriggered: appController.playSmartDiscoveryTrack()
            }
        }

        Rectangle {
            visible: appController.discoverStatus.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            implicitHeight: statusRow.implicitHeight + Theme.px(16)
            radius: Theme.radiusNav
            color: Theme.bgSurface

            RowLayout {
                id: statusRow
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 10

                Kirigami.Icon {
                    source: appController.discoverActiveMode === "smart" ? "compass" : "roll"
                    Layout.preferredWidth: Theme.iconMd
                    Layout.preferredHeight: Theme.iconMd
                    color: Theme.accent
                }

                Controls.Label {
                    Layout.fillWidth: true
                    text: appController.discoverStatus
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSm
                    elide: Text.ElideRight
                }
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            type: Kirigami.MessageType.Information
            visible: appController.discoverError.length > 0
            text: appController.discoverError
        }

        // Session Discovery History
        ColumnLayout {
            visible: appController.discoverHistoryModel.count > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                SectionHeader {
                    Layout.fillWidth: true
                    title: i18n("Discovered This Session")
                    badgeText: String(appController.discoverHistoryModel.count)
                }

                Controls.ToolButton {
                    id: clearDiscoverBtn
                    flat: true
                    hoverEnabled: true
                    focusPolicy: Qt.NoFocus
                    leftPadding: Theme.px(12)
                    rightPadding: Theme.px(12)
                    topPadding: Theme.px(5)
                    bottomPadding: Theme.px(5)
                    text: i18n("Clear")
                    onClicked: appController.clearDiscoverHistory()

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: clearDiscoverBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    }

                    contentItem: Controls.Label {
                        text: clearDiscoverBtn.text
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                        color: clearDiscoverBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: appController.discoverHistoryModel
                    delegate: TrackDelegate {
                        required property int index
                        required property var trackMap

                        Layout.fillWidth: true
                        trackIndex: index
                        trackData: trackMap
                        isActiveTrack: playbackController.hasTrack
                                       && playbackController.currentTrack.videoId === trackMap.videoId

                        onPlayRequested: function(idx) { appController.playTrackModelAt(appController.discoverHistoryModel, idx) }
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
            }
        }

        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.margins: 36
            visible: appController.discoverHistoryModel.count === 0 && !appController.discoverLoading
            icon.name: "compass"
            text: i18n("Ready to explore")
            explanation: i18n("Choose Pure Random for completely unbiased tracks, or Smart Discovery for unheard songs matched to your taste.")
        }
    }
}
