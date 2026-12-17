import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Shapes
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
    signal openAlbum(string browseId)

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
        property int size: Math.max(24, Math.round(Theme.barPx(32) / 2) * 2)
        property int iconSize: Math.max(12, Math.round(Theme.barPx(16) / 2) * 2)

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
                id: trackMetaCol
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
                    visible: !playbackController.hasTrack
                    Layout.fillWidth: true
                    text: i18n("Select a song to start listening")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSm
                    elide: Text.ElideRight
                }

                RowLayout {
                    id: playerMetaSubRow
                    visible: playbackController.hasTrack
                    Layout.fillWidth: true
                    spacing: Theme.px(5)

                    readonly property string albumTitleText: playbackController.currentTrack.albumTitle || ""
                    readonly property string artistText: playbackController.currentTrack.artistDisplay || ""
                    readonly property bool hasAlbum: albumTitleText.length > 0

                    Controls.Label {
                        id: playerArtistLbl
                        readonly property bool canOpen: (playbackController.currentTrack.primaryArtistBrowseId || "").length > 0
                        Layout.fillWidth: !playerMetaSubRow.hasAlbum
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: playerMetaSubRow.hasAlbum
                                             ? Math.max(Theme.px(70), Math.floor(trackMetaCol.width * 0.50))
                                             : Number.POSITIVE_INFINITY
                        text: playerMetaSubRow.artistText
                        color: (canOpen && playerArtistMouse.containsMouse) ? Theme.textPrimary : Theme.textSecondary
                        font.pixelSize: Theme.fontSm
                        font.underline: canOpen && playerArtistMouse.containsMouse
                        elide: Text.ElideRight

                        MouseArea {
                            id: playerArtistMouse
                            anchors.fill: parent
                            enabled: playerArtistLbl.canOpen
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: root.openArtist(playbackController.currentTrack.primaryArtistBrowseId)
                        }

                        Controls.ToolTip.text: i18n("Go to artist: %1", playerMetaSubRow.artistText)
                        Controls.ToolTip.visible: playerArtistLbl.canOpen && playerArtistMouse.containsMouse
                        Controls.ToolTip.delay: 400
                    }

                    Controls.Label {
                        visible: playerMetaSubRow.hasAlbum && playerMetaSubRow.artistText.length > 0
                        text: "•"
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSm
                    }

                    Controls.Label {
                        id: playerAlbumLbl
                        readonly property bool canOpen: (playbackController.currentTrack.albumBrowseId || "").length > 0
                        visible: playerMetaSubRow.hasAlbum
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: playerMetaSubRow.albumTitleText
                        color: (canOpen && playerAlbumMouse.containsMouse) ? Theme.textPrimary : Theme.textMuted
                        font.pixelSize: Theme.fontSm
                        font.underline: canOpen && playerAlbumMouse.containsMouse
                        elide: Text.ElideRight

                        MouseArea {
                            id: playerAlbumMouse
                            anchors.fill: parent
                            enabled: playerAlbumLbl.canOpen
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: root.openAlbum(playbackController.currentTrack.albumBrowseId)
                        }

                        Controls.ToolTip.text: i18n("Go to album: %1", playerMetaSubRow.albumTitleText)
                        Controls.ToolTip.visible: playerAlbumLbl.canOpen && playerAlbumMouse.containsMouse
                        Controls.ToolTip.delay: 400
                    }
                }
            }

            RowLayout {
                visible: playbackController.hasTrack
                Layout.alignment: Qt.AlignVCenter
                spacing: 2

                // Dislike button using custom crisp thumbs-down Shape (avoids missing "handoff" icon)
                Item {
                    id: dislikeBtn
                    readonly property bool isDisliked: playbackController.currentTrack.likeStatus === "DISLIKE"
                    readonly property color iconTint: isDisliked
                                                     ? Theme.danger
                                                     : (dislikeMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                    readonly property int btnSize: Math.max(24, Math.round(Theme.barPx(32) / 2) * 2)
                    readonly property int iconDim: Math.max(12, Math.round(Theme.barPx(16) / 2) * 2)

                    implicitWidth: btnSize
                    implicitHeight: btnSize

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radiusPill
                        color: dislikeBtn.isDisliked
                               ? Theme.withAlpha(Theme.danger, 0.16)
                               : (dislikeMouse.containsMouse ? Theme.hoverOverlayStrong : "transparent")
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    }

                    Item {
                        anchors.centerIn: parent
                        width: dislikeBtn.iconDim
                        height: dislikeBtn.iconDim

                        Shape {
                            anchors.fill: parent
                            preferredRendererType: Shape.CurveRenderer
                            transform: Scale {
                                origin.x: 0
                                origin.y: 0
                                xScale: dislikeBtn.iconDim / 24.0
                                yScale: dislikeBtn.iconDim / 24.0
                            }

                            ShapePath {
                                strokeColor: dislikeBtn.iconTint
                                strokeWidth: dislikeBtn.isDisliked ? 0.8 : 1.7
                                fillColor: dislikeBtn.isDisliked ? Theme.danger : "transparent"
                                joinStyle: ShapePath.RoundJoin
                                PathSvg {
                                    path: "M15 3H6c-.83 0-1.54.5-1.84 1.22l-3.02 7.05c-.09.23-.14.47-.14.73v2c0 1.1.9 2 2 2h6.31l-.95 4.57-.03.32c0 .41.17.79.44 1.06L9.83 23l6.59-6.59c.36-.36.58-.86.58-1.41V5c0-1.1-.9-2-2-2z M19 3h4v12h-4z"
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: dislikeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            const cur = playbackController.currentTrack.likeStatus
                            playbackController.setTrackRating(playbackController.currentTrack.videoId,
                                                            cur === "DISLIKE" ? "INDIFFERENT" : "DISLIKE")
                        }
                    }

                    Controls.ToolTip.text: dislikeBtn.isDisliked ? i18n("Remove dislike") : i18n("Dislike")
                    Controls.ToolTip.visible: dislikeMouse.containsMouse
                    Controls.ToolTip.delay: 400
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

            // Circular Theme.accent Play/Pause Button (even integer dimensions, optically centered)
            Item {
                id: playPauseBtn
                readonly property int btnSize: Math.max(32, Math.round(Theme.barPx(42) / 2) * 2)
                readonly property int iconDim: Math.max(14, Math.round(Theme.barPx(18) / 2) * 2)
                readonly property bool isBusy: playbackController.resolving || mpvController.playbackState === MpvController.Loading

                Layout.preferredWidth: btnSize
                Layout.preferredHeight: btnSize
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
                    visible: playPauseBtn.isBusy
                    width: playPauseBtn.iconDim
                    height: playPauseBtn.iconDim
                    color: Theme.onAccent
                    source: "view-refresh"
                }

                // Centered crisp pause bars
                Row {
                    anchors.centerIn: parent
                    visible: !playPauseBtn.isBusy && mpvController.playing
                    readonly property int barW: Math.max(3, Math.round(playPauseBtn.iconDim * 0.22))
                    readonly property int barH: Math.max(10, Math.round(playPauseBtn.iconDim * 0.72 / 2) * 2)
                    spacing: Math.max(3, Math.round(playPauseBtn.iconDim * 0.20))

                    Rectangle {
                        width: parent.barW
                        height: parent.barH
                        radius: Math.max(1, Math.floor(parent.barW / 3))
                        color: Theme.onAccent
                    }
                    Rectangle {
                        width: parent.barW
                        height: parent.barH
                        radius: Math.max(1, Math.floor(parent.barW / 3))
                        color: Theme.onAccent
                    }
                }

                // Optically centered Play triangle (nudged right so triangle centroid aligns with circle center)
                Shape {
                    id: playTriShape
                    visible: !playPauseBtn.isBusy && !mpvController.playing
                    readonly property int triW: Math.max(10, Math.round(playPauseBtn.iconDim * 0.68))
                    readonly property int triH: Math.max(12, Math.round(playPauseBtn.iconDim * 0.78 / 2) * 2)
                    width: triW
                    height: triH
                    x: Math.round((playPauseBtn.btnSize - triW) / 2.0 + triW * 0.14)
                    y: Math.round((playPauseBtn.btnSize - triH) / 2.0)
                    preferredRendererType: Shape.CurveRenderer

                    ShapePath {
                        strokeWidth: -1
                        strokeColor: "transparent"
                        fillColor: Theme.onAccent
                        startX: 0
                        startY: 0
                        PathLine { x: playTriShape.triW; y: playTriShape.triH / 2.0 }
                        PathLine { x: 0; y: playTriShape.triH }
                        PathLine { x: 0; y: 0 }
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

            Item {
                Layout.preferredWidth: Theme.px(48)
                Layout.preferredHeight: Theme.px(24)

                readonly property real activePos: seekSlider.pressed ? seekSlider.value : mpvController.position
                readonly property bool showRem: ytmSettings.showRemainingTime && mpvController.duration > 0

                Controls.Label {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    text: parent.showRem
                          ? ("-" + root.formatTime(Math.max(0, mpvController.duration - parent.activePos)))
                          : root.formatTime(mpvController.duration)
                    color: durMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary
                    font.pixelSize: Theme.fontXs
                    elide: Text.ElideRight
                }

                MouseArea {
                    id: durMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        ytmSettings.showRemainingTime = !ytmSettings.showRemainingTime
                        ytmSettings.save()
                    }
                }

                Controls.ToolTip.text: parent.showRem
                                        ? i18n("Showing remaining time — click for total duration")
                                        : i18n("Showing total duration — click for remaining time")
                Controls.ToolTip.visible: durMouse.containsMouse
                Controls.ToolTip.delay: 400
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
