import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Rectangle {
    id: root

    property bool nowPlayingOpen: false
    property bool sidePanelOpen: true
    property int activeNowPlayingTab: 0
    signal toggleNowPlaying()
    signal openNowPlayingTab(int tabIndex)
    signal openEqualizer()
    signal openMiniPlayer()
    signal openArtist(string browseId)

    implicitHeight: Theme.playerBarHeight
    color: Theme.bgSurface

    readonly property color ambientTint: playbackController.hasTrack
                                         ? Theme.ambientColor
                                         : Theme.bgSurface

    function formatTime(secs) {
        const s = Math.max(0, Math.floor(secs))
        const h = Math.floor(s / 3600)
        const m = Math.floor((s % 3600) / 60)
        const rem = s % 60
        const pad = function(n) { return n < 10 ? "0" + n : "" + n }
        return h > 0 ? (h + ":" + pad(m) + ":" + pad(rem)) : (m + ":" + pad(rem))
    }

    // Subtle horizontal ambient gradient wash from album art
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop {
                position: 0.0
                color: playbackController.hasTrack
                       ? Theme.withAlpha(root.ambientTint, (Theme.isDark ? 0.22 : 0.12) * Theme.ambientStrength)
                       : "transparent"
            }
            GradientStop {
                position: 0.52
                color: playbackController.hasTrack
                       ? Theme.withAlpha(root.ambientTint, (Theme.isDark ? 0.08 : 0.04) * Theme.ambientStrength)
                       : "transparent"
            }
            GradientStop { position: 1.0; color: "transparent" }
        }
    }

    // Whisper-thin top hairline
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 1
        color: Theme.hairline
        opacity: 0.85
        z: 1
    }

    // Full-width top-edge interactive seek slider (2.5px resting, 5px + glowing handle on hover/drag)
    Controls.Slider {
        id: seekSlider
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: -4
        height: 14
        padding: 0
        z: 4
        from: 0
        to: Math.max(1.0, mpvController.duration)
        enabled: playbackController.hasTrack && mpvController.duration > 0
        value: pressed ? value : mpvController.position
        onMoved: mpvController.seek(value)

        background: Item {
            x: 0
            y: 4
            width: seekSlider.width
            height: (seekSlider.hovered || seekSlider.pressed) ? 5 : 2.5

            Behavior on height { NumberAnimation { duration: Theme.durFast } }

            Rectangle {
                anchors.fill: parent
                color: Theme.trackRail

                // Buffered segment
                Rectangle {
                    width: Math.min(parent.width,
                                    parent.width * (mpvController.bufferedPosition / Math.max(1.0, mpvController.duration)))
                    height: parent.height
                    color: Theme.trackBuffer
                }

                // Active accent progress
                Rectangle {
                    width: seekSlider.visualPosition * parent.width
                    height: parent.height
                    color: Theme.accent
                }
            }
        }

        handle: Item {
            x: Math.max(-2, Math.min(seekSlider.width - width + 2,
                                     seekSlider.visualPosition * seekSlider.width - width / 2))
            y: (seekSlider.hovered || seekSlider.pressed) ? -1.5 : 1
            width: (seekSlider.hovered || seekSlider.pressed) ? 16 : 0
            height: width
            opacity: (seekSlider.hovered || seekSlider.pressed) ? 1.0 : 0.0

            Behavior on width { NumberAnimation { duration: Theme.durFast } }
            Behavior on opacity { NumberAnimation { duration: Theme.durFast } }

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: Theme.accentGlow
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.max(0, parent.width - 4)
                height: width
                radius: width / 2
                color: Theme.accent
            }
        }

        Controls.ToolTip {
            parent: seekSlider
            x: Math.max(8, Math.min(seekSlider.width - width - 8,
                                    seekSlider.visualPosition * seekSlider.width - width / 2))
            y: -height - 6
            visible: seekSlider.enabled && (seekSlider.hovered || seekSlider.pressed)
            text: root.formatTime(seekSlider.pressed ? seekSlider.value : mpvController.position)
        }
    }

    component BarIconButton: Item {
        id: btn

        property string iconName: ""
        property string tooltipText: ""
        property bool active: false
        property bool enabledBtn: true
        property color iconColor: active ? Theme.accent : (btnMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
        property int size: Theme.px(32)
        property int iconSize: Theme.iconMd

        signal clicked()

        implicitWidth: size
        implicitHeight: size
        opacity: enabledBtn ? 1.0 : 0.36

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusPill
            color: btn.active
                   ? Theme.accentSubtle
                   : (btnMouse.containsMouse && btn.enabledBtn ? Theme.hoverOverlayStrong : "transparent")
            Behavior on color { ColorAnimation { duration: Theme.durFast } }
        }

        Kirigami.Icon {
            anchors.centerIn: parent
            width: btn.iconSize
            height: btn.iconSize
            source: btn.iconName
            color: btn.iconColor
        }

        MouseArea {
            id: btnMouse
            anchors.fill: parent
            enabled: btn.enabledBtn
            hoverEnabled: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: btn.clicked()
        }

        Controls.ToolTip.text: btn.tooltipText
        Controls.ToolTip.visible: btn.tooltipText.length > 0 && btnMouse.containsMouse
        Controls.ToolTip.delay: 400
    }

    Item {
        id: barContent
        anchors.fill: parent
        anchors.topMargin: 4
        anchors.leftMargin: 16
        anchors.rightMargin: 16

        // Left: Shadowed Artwork, Title, Artist, Like/Dislike
        RowLayout {
            id: leftZone
            anchors.left: parent.left
            anchors.right: centerTransport.left
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 12

            Kirigami.ShadowedRectangle {
                Layout.preferredWidth: Theme.px(52)
                Layout.preferredHeight: Theme.px(52)
                Layout.minimumWidth: Theme.px(52)
                Layout.minimumHeight: Theme.px(52)
                Layout.alignment: Qt.AlignVCenter
                radius: Theme.radiusCard
                color: Theme.bgElevated
                shadow.size: Theme.px(16)
                shadow.yOffset: Theme.px(4)
                shadow.color: Theme.shadowColor

                RoundedImage {
                    anchors.fill: parent
                    radius: Theme.radiusCard
                    maxDecodeSize: 128
                    forceShader: true
                    source: playbackController.hasTrack
                            ? appController.artworkUrlFor(playbackController.currentTrack.thumbnailUrl || "")
                            : ""
                    fallbackIcon: "media-optical"
                    fallbackIconSize: Theme.px(20)
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleNowPlaying()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 64
                Layout.alignment: Qt.AlignVCenter
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.px(6)

                    Controls.Label {
                        Layout.fillWidth: true
                        text: playbackController.hasTrack
                              ? (playbackController.currentTrack.title || "")
                              : i18n("Nothing playing")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.toggleNowPlaying()
                        }
                    }

                    Rectangle {
                        visible: playbackController.hasTrack && queueManager.autoplayRadioActive
                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: radioBadgeLbl.implicitWidth + Theme.px(10)
                        implicitHeight: Theme.px(16)
                        radius: Theme.radiusPill
                        color: Theme.accentSubtle

                        Controls.Label {
                            id: radioBadgeLbl
                            anchors.centerIn: parent
                            text: i18n("RADIO")
                            color: Theme.accent
                            font.pixelSize: Math.max(8, Theme.px(9))
                            font.weight: Font.Bold
                        }
                    }
                }

                Controls.Label {
                    Layout.fillWidth: true
                    text: playbackController.hasTrack
                          ? (playbackController.currentTrack.artistDisplay || "")
                          : i18n("Select a song to start listening")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSm
                    elide: Text.ElideRight

                    MouseArea {
                        anchors.fill: parent
                        enabled: playbackController.hasTrack
                                 && (playbackController.currentTrack.primaryArtistBrowseId || "").length > 0
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: root.openArtist(playbackController.currentTrack.primaryArtistBrowseId)
                    }
                }
            }

            RowLayout {
                visible: playbackController.hasTrack
                Layout.alignment: Qt.AlignVCenter
                spacing: 2

                BarIconButton {
                    iconName: playbackController.currentTrack.likeStatus === "DISLIKE" ? "rating-unrated" : "handoff"
                    iconColor: playbackController.currentTrack.likeStatus === "DISLIKE" ? Theme.danger : Theme.textSecondary
                    tooltipText: i18n("Dislike")
                    onClicked: {
                        const cur = playbackController.currentTrack.likeStatus
                        playbackController.setTrackRating(playbackController.currentTrack.videoId,
                                                        cur === "DISLIKE" ? "INDIFFERENT" : "DISLIKE")
                    }
                }

                BarIconButton {
                    iconName: playbackController.currentTrack.likeStatus === "LIKE" ? "rating" : "rating-unrated"
                    iconColor: playbackController.currentTrack.likeStatus === "LIKE" ? Theme.accent : Theme.textSecondary
                    active: playbackController.currentTrack.likeStatus === "LIKE"
                    tooltipText: i18n("Like")
                    onClicked: playbackController.toggleLikeCurrent()
                }
            }
        }

        // Dead-centered Transport + Timestamps
        RowLayout {
            id: centerTransport
            anchors.centerIn: parent
            spacing: Theme.px(8)

            Controls.Label {
                Layout.preferredWidth: Theme.px(44)
                horizontalAlignment: Text.AlignRight
                text: root.formatTime(seekSlider.pressed ? seekSlider.value : mpvController.position)
                color: Theme.textSecondary
                font.pixelSize: Theme.fontXs
            }

            BarIconButton {
                iconName: "media-playlist-shuffle"
                active: queueManager.shuffle
                tooltipText: i18n("Shuffle")
                onClicked: queueManager.toggleShuffle()
            }

            BarIconButton {
                iconName: "media-skip-backward"
                enabledBtn: queueManager.hasPrevious
                tooltipText: i18n("Previous")
                onClicked: playbackController.previous()
            }

            // Circular Theme.accent Play/Pause Button (scaled, soft accent glow)
            Item {
                id: playPauseBtn
                Layout.preferredWidth: Theme.px(42)
                Layout.preferredHeight: Theme.px(42)
                opacity: playbackController.hasTrack ? 1.0 : 0.45

                Kirigami.ShadowedRectangle {
                    anchors.fill: parent
                    radius: width / 2
                    shadow.size: playMouse.containsMouse ? Theme.px(16) : Theme.px(10)
                    shadow.yOffset: Theme.px(2)
                    shadow.color: Theme.accentGlow
                    color: playMouse.pressed
                           ? Theme.accentPressed
                           : (playMouse.containsMouse ? Theme.accentHover : Theme.accent)
                    scale: playMouse.pressed ? 0.94 : (playMouse.containsMouse ? 1.05 : 1.0)

                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    Behavior on scale { NumberAnimation { duration: Theme.durFast; easing.type: Theme.easeStandard } }
                }

                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Theme.px(20)
                    height: Theme.px(20)
                    color: Theme.onAccent
                    source: {
                        if (playbackController.resolving || mpvController.playbackState === MpvController.Loading) {
                            return "view-refresh"
                        }
                        return mpvController.playing ? "media-playback-pause" : "media-playback-start"
                    }
                }

                MouseArea {
                    id: playMouse
                    anchors.fill: parent
                    enabled: playbackController.hasTrack
                    hoverEnabled: true
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: mpvController.togglePlayPause()
                }
            }

            BarIconButton {
                iconName: "media-skip-forward"
                enabledBtn: queueManager.hasNext || playbackController.hasTrack
                tooltipText: i18n("Next")
                onClicked: playbackController.next()
            }

            BarIconButton {
                iconName: queueManager.repeatMode === QueueManager.One
                          ? "media-playlist-repeat-song"
                          : "media-playlist-repeat"
                active: queueManager.repeatMode !== QueueManager.Off
                tooltipText: {
                    if (queueManager.repeatMode === QueueManager.One) return i18n("Repeat One")
                    if (queueManager.repeatMode === QueueManager.All) return i18n("Repeat All")
                    return i18n("Repeat Off")
                }
                onClicked: queueManager.cycleRepeatMode()
            }

            Controls.Label {
                Layout.preferredWidth: Theme.px(44)
                text: root.formatTime(mpvController.duration)
                color: Theme.textSecondary
                font.pixelSize: Theme.fontXs
            }
        }

        // Right: Lyrics, Queue, Equalizer, Mute/Volume, Mini-Player, Now Playing toggle
        RowLayout {
            id: rightZone
            anchors.left: centerTransport.right
            anchors.leftMargin: 16
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4

            Item { Layout.fillWidth: true }

            BarIconButton {
                iconName: "view-media-lyrics"
                active: root.nowPlayingOpen && root.sidePanelOpen && root.activeNowPlayingTab === 1
                tooltipText: active ? i18n("Hide Lyrics") : i18n("Lyrics")
                onClicked: root.openNowPlayingTab(1)
            }

            BarIconButton {
                iconName: "view-media-playlist"
                active: root.nowPlayingOpen && root.sidePanelOpen && root.activeNowPlayingTab === 0
                tooltipText: active ? i18n("Hide Queue") : i18n("Queue")
                onClicked: root.openNowPlayingTab(0)
            }

            BarIconButton {
                iconName: "view-media-equalizer"
                tooltipText: i18n("Equalizer")
                onClicked: root.openEqualizer()
            }

            BarIconButton {
                iconName: mpvController.muted || mpvController.volume === 0
                          ? "audio-volume-muted"
                          : (mpvController.volume < 40 ? "audio-volume-low" : "audio-volume-high")
                tooltipText: mpvController.muted ? i18n("Unmute") : i18n("Mute")
                onClicked: mpvController.setMuted(!mpvController.muted)
            }

            Controls.Slider {
                id: volSlider
                Layout.preferredWidth: Math.min(Theme.px(92), Math.max(Theme.px(54), root.width * 0.07))
                implicitHeight: 24
                padding: 0
                from: 0
                to: 100
                stepSize: 1
                value: mpvController.volume
                onMoved: mpvController.setVolume(Math.round(value))

                background: Rectangle {
                    x: 0
                    y: parent.height / 2 - 2
                    width: volSlider.width
                    height: 4
                    radius: 2
                    color: Theme.trackRail

                    Rectangle {
                        width: volSlider.visualPosition * parent.width
                        height: parent.height
                        radius: 2
                        color: mpvController.muted ? Theme.textMuted : Theme.accent
                    }
                }

                handle: Rectangle {
                    x: Math.max(0, Math.min(volSlider.width - width,
                                            volSlider.visualPosition * (volSlider.width - width)))
                    y: volSlider.height / 2 - height / 2
                    width: (volSlider.hovered || volSlider.pressed) ? 12 : 8
                    height: width
                    radius: width / 2
                    color: Theme.textPrimary
                    Behavior on width { NumberAnimation { duration: Theme.durFast } }
                }

                WheelHandler {
                    onWheel: function(event) {
                        const delta = event.angleDelta.y > 0 ? 5 : -5
                        mpvController.setVolume(mpvController.volume + delta)
                    }
                }
            }

            BarIconButton {
                iconName: "window-minimize"
                tooltipText: i18n("Mini Player")
                onClicked: root.openMiniPlayer()
            }

            BarIconButton {
                iconName: root.nowPlayingOpen ? "arrow-down" : "arrow-up"
                active: root.nowPlayingOpen
                tooltipText: i18n("Now Playing")
                onClicked: root.toggleNowPlaying()
            }
        }
    }
}
