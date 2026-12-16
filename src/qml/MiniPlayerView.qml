import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Item {
    id: root

    property var windowRef: null
    property bool showWindowControls: false

    signal expandRequested()
    signal closeRequested()

    readonly property color ambientTint: playbackController.hasTrack
                                         ? Theme.ambientColor
                                         : Theme.bgSurface

    function formatTime(secs) {
        const s = Math.max(0, Math.floor(secs))
        const m = Math.floor(s / 60)
        const rem = s % 60
        return m + ":" + (rem < 10 ? "0" + rem : rem)
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgCanvas
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: playbackController.hasTrack
                       ? Theme.withAlpha(root.ambientTint, (Theme.isDark ? 0.34 : 0.16) * Theme.ambientStrength)
                       : "transparent"
            }
            GradientStop { position: 0.72; color: "transparent" }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14

        // Top Header (Draggable on Wayland + Full View + Close)
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 28

                Controls.Label {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: i18n("KYTMUSIC MINI")
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontXs
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.9
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    property real pressX: 0
                    property real pressY: 0
                    property bool dragStarted: false

                    onPressed: function(mouse) {
                        pressX = mouse.x
                        pressY = mouse.y
                        dragStarted = false
                    }
                    onPositionChanged: function(mouse) {
                        if (pressed && !dragStarted && root.windowRef
                                && (Math.abs(mouse.x - pressX) > 3 || Math.abs(mouse.y - pressY) > 3)) {
                            dragStarted = true
                            root.windowRef.startSystemMove()
                        }
                    }
                }
            }

            Rectangle {
                implicitWidth: fullRow.implicitWidth + 20
                implicitHeight: 28
                radius: Theme.radiusPill
                color: fullMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface
                Behavior on color { ColorAnimation { duration: Theme.durFast } }

                RowLayout {
                    id: fullRow
                    anchors.centerIn: parent
                    spacing: 5
                    Kirigami.Icon {
                        source: "view-restore"
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                        color: Theme.textPrimary
                    }
                    Controls.Label {
                        text: i18n("Full View")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                    }
                }

                MouseArea {
                    id: fullMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.expandRequested()
                }
            }

            Controls.ToolButton {
                id: miniCloseBtn
                visible: root.showWindowControls
                implicitWidth: 28
                implicitHeight: 28
                padding: 0
                focusPolicy: Qt.NoFocus
                Accessible.name: i18n("Close window")
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Close")
                onClicked: root.closeRequested()

                background: Rectangle {
                    radius: Theme.radiusCard
                    color: miniCloseBtn.hovered ? "#D93848" : "transparent"
                }
                contentItem: Item {
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: 14
                        height: 14
                        source: "window-close"
                        color: miniCloseBtn.hovered ? "#FFFFFF" : Theme.textSecondary
                    }
                }
            }
        }

        Kirigami.ShadowedRectangle {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Theme.px(196)
            Layout.preferredHeight: Theme.px(196)
            Layout.minimumWidth: Theme.px(180)
            Layout.minimumHeight: Theme.px(180)
            radius: Theme.radiusArtworkLg
            color: Theme.bgSurface
            shadow.size: Theme.px(36)
            shadow.yOffset: Theme.px(12)
            shadow.color: Theme.shadowColor

            RoundedImage {
                anchors.fill: parent
                radius: Theme.radiusArtworkLg
                maxDecodeSize: 384
                source: (root.visible && playbackController.hasTrack)
                        ? appController.artworkUrlFor(playbackController.currentTrack.thumbnailUrl || "")
                        : ""
                fallbackIcon: "media-optical"
                fallbackIconSize: Theme.px(44)
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Controls.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: playbackController.hasTrack ? (playbackController.currentTrack.title || "") : i18n("Idle")
                color: Theme.textPrimary
                font.pixelSize: Theme.fontSubhead
                font.weight: Font.Bold
                elide: Text.ElideRight
            }

            Controls.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: playbackController.hasTrack ? (playbackController.currentTrack.artistDisplay || "") : ""
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSm
                elide: Text.ElideRight
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Controls.Slider {
                id: miniSlider
                Layout.fillWidth: true
                implicitHeight: 18
                padding: 0
                from: 0
                to: Math.max(1.0, mpvController.duration)
                value: pressed ? value : mpvController.position
                enabled: playbackController.hasTrack && mpvController.duration > 0
                onMoved: mpvController.seek(value)

                background: Rectangle {
                    x: 0
                    y: parent.height / 2 - 2
                    width: miniSlider.width
                    height: 4
                    radius: 2
                    color: Theme.trackRail

                    Rectangle {
                        width: miniSlider.visualPosition * parent.width
                        height: parent.height
                        radius: 2
                        color: Theme.accent
                    }
                }

                handle: Rectangle {
                    x: Math.max(0, Math.min(miniSlider.width - width,
                                            miniSlider.visualPosition * (miniSlider.width - width)))
                    y: miniSlider.height / 2 - height / 2
                    width: (miniSlider.hovered || miniSlider.pressed) ? 12 : 8
                    height: width
                    radius: width / 2
                    color: Theme.textPrimary
                    Behavior on width { NumberAnimation { duration: Theme.durFast } }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Controls.Label {
                    text: root.formatTime(miniSlider.pressed ? miniSlider.value : mpvController.position)
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontXs
                }
                Item { Layout.fillWidth: true }
                Item {
                    implicitWidth: miniDurLbl.implicitWidth
                    implicitHeight: miniDurLbl.implicitHeight
                    readonly property real activePos: miniSlider.pressed ? miniSlider.value : mpvController.position
                    readonly property bool showRem: ytmSettings.showRemainingTime && mpvController.duration > 0

                    Controls.Label {
                        id: miniDurLbl
                        text: parent.showRem
                              ? ("-" + root.formatTime(Math.max(0, mpvController.duration - parent.activePos)))
                              : root.formatTime(mpvController.duration)
                        color: miniDurMouse.containsMouse ? Theme.textPrimary : Theme.textMuted
                        font.pixelSize: Theme.fontXs
                    }

                    MouseArea {
                        id: miniDurMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            ytmSettings.showRemainingTime = !ytmSettings.showRemainingTime
                            ytmSettings.save()
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 18

            Controls.ToolButton {
                id: miniPrevBtn
                flat: true
                hoverEnabled: true
                padding: 0
                implicitWidth: Theme.px(36)
                implicitHeight: Theme.px(36)
                focusPolicy: Qt.NoFocus
                enabled: queueManager.hasPrevious
                opacity: enabled ? 1.0 : 0.36
                Accessible.name: i18n("Previous")
                onClicked: playbackController.previous()

                background: Rectangle {
                    radius: Theme.radiusPill
                    color: miniPrevBtn.hovered && miniPrevBtn.enabled ? Theme.hoverOverlayStrong : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }
                contentItem: Item {
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Theme.iconMd
                        height: Theme.iconMd
                        source: "media-skip-backward"
                        color: miniPrevBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                    }
                }
            }

            Item {
                id: miniPlayBtn
                readonly property int btnSize: Math.max(36, Math.round(Theme.px(46) / 2) * 2)
                readonly property int iconDim: Math.max(16, Math.round(Theme.px(20) / 2) * 2)

                Layout.preferredWidth: btnSize
                Layout.preferredHeight: btnSize
                opacity: playbackController.hasTrack ? 1.0 : 0.45

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: miniPlayMouse.containsMouse ? Theme.accentHover : Theme.accent
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                Row {
                    anchors.centerIn: parent
                    visible: mpvController.playing
                    readonly property int barW: Math.max(3, Math.round(miniPlayBtn.iconDim * 0.22))
                    readonly property int barH: Math.max(12, Math.round(miniPlayBtn.iconDim * 0.72 / 2) * 2)
                    spacing: Math.max(3, Math.round(miniPlayBtn.iconDim * 0.20))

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

                Shape {
                    id: miniPlayTriShape
                    visible: !mpvController.playing
                    readonly property int triW: Math.max(11, Math.round(miniPlayBtn.iconDim * 0.68))
                    readonly property int triH: Math.max(14, Math.round(miniPlayBtn.iconDim * 0.78 / 2) * 2)
                    width: triW
                    height: triH
                    x: Math.round((miniPlayBtn.btnSize - triW) / 2.0 + triW * 0.14)
                    y: Math.round((miniPlayBtn.btnSize - triH) / 2.0)
                    preferredRendererType: Shape.CurveRenderer

                    ShapePath {
                        strokeWidth: -1
                        strokeColor: "transparent"
                        fillColor: Theme.onAccent
                        startX: 0
                        startY: 0
                        PathLine { x: miniPlayTriShape.triW; y: miniPlayTriShape.triH / 2.0 }
                        PathLine { x: 0; y: miniPlayTriShape.triH }
                        PathLine { x: 0; y: 0 }
                    }
                }

                MouseArea {
                    id: miniPlayMouse
                    anchors.fill: parent
                    enabled: playbackController.hasTrack
                    hoverEnabled: true
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: mpvController.togglePlayPause()
                }
            }

            Controls.ToolButton {
                id: miniNextBtn
                flat: true
                hoverEnabled: true
                padding: 0
                implicitWidth: Theme.px(36)
                implicitHeight: Theme.px(36)
                focusPolicy: Qt.NoFocus
                enabled: queueManager.hasNext || playbackController.hasTrack
                opacity: enabled ? 1.0 : 0.36
                Accessible.name: i18n("Next")
                onClicked: playbackController.next()

                background: Rectangle {
                    radius: Theme.radiusPill
                    color: miniNextBtn.hovered && miniNextBtn.enabled ? Theme.hoverOverlayStrong : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }
                contentItem: Item {
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Theme.iconMd
                        height: Theme.iconMd
                        source: "media-skip-forward"
                        color: miniNextBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                    }
                }
            }
        }
    }
}
