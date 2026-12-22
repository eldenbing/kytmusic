import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

// Seamless 48px top bar blending into Theme.bgCanvas with Back pill, bold title,
// optional page actions, native Wayland drag-to-move, and integrated window controls.
Rectangle {
    id: root

    property string pageTitle: ""
    property bool canGoBack: false
    property bool canGoForward: false
    property bool anonymousMode: false
    property bool showRefresh: false
    property bool showNewPlaylist: false
    property bool newPlaylistEnabled: false
    property bool showWindowControls: false
    property bool isMaximized: false
    property var windowRef: null

    signal backRequested()
    signal forwardRequested()
    signal anonymousBadgeClicked()
    signal refreshRequested()
    signal newPlaylistRequested()
    signal minimizeRequested()
    signal maximizeRestoreRequested()
    signal closeRequested()

    implicitHeight: Theme.headerHeight
    color: "transparent"

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 14
        spacing: 8

            // Pill Back button
            Controls.ToolButton {
                id: backBtn
                implicitWidth: Theme.px(32)
                implicitHeight: Theme.px(32)
                padding: 0
                enabled: root.canGoBack
                focusPolicy: Qt.NoFocus
                Accessible.name: i18n("Back")
                Controls.ToolTip.visible: hovered && enabled
                Controls.ToolTip.text: i18n("Back (Alt+Left)")
                onClicked: root.backRequested()

                background: Rectangle {
                    radius: width / 2
                    color: backBtn.hovered && backBtn.enabled ? Theme.glassElevated : Theme.glassSurface
                    opacity: backBtn.enabled ? 1.0 : 0.36
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                contentItem: Item {
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Theme.px(15)
                        height: Theme.px(15)
                        source: "go-previous"
                        color: Theme.textPrimary
                        opacity: backBtn.enabled ? 1.0 : 0.40
                    }
                }
            }

            // Pill Forward button
            Controls.ToolButton {
                id: forwardBtn
                implicitWidth: Theme.px(32)
                implicitHeight: Theme.px(32)
                padding: 0
                enabled: root.canGoForward
                focusPolicy: Qt.NoFocus
                Accessible.name: i18n("Forward")
                Controls.ToolTip.visible: hovered && enabled
                Controls.ToolTip.text: i18n("Forward (Alt+Right)")
                onClicked: root.forwardRequested()

                background: Rectangle {
                    radius: width / 2
                    color: forwardBtn.hovered && forwardBtn.enabled ? Theme.glassElevated : Theme.glassSurface
                    opacity: forwardBtn.enabled ? 1.0 : 0.36
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                contentItem: Item {
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Theme.px(15)
                        height: Theme.px(15)
                        source: "go-next"
                        color: Theme.textPrimary
                        opacity: forwardBtn.enabled ? 1.0 : 0.40
                    }
                }
            }

            Controls.Label {
                text: root.pageTitle
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: Theme.textPrimary
                font.pixelSize: Theme.px(17)
                font.weight: Font.Bold
                Layout.leftMargin: 4
                Layout.alignment: Qt.AlignVCenter
            }

            // Draggable Wayland titlebar spacer
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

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
                    onDoubleClicked: {
                        dragStarted = false
                        root.maximizeRestoreRequested()
                    }
                }
            }

            // Ephemeral Anonymous Mode Pill
            Rectangle {
                visible: root.anonymousMode
                implicitWidth: anonRow.implicitWidth + Theme.px(20)
                implicitHeight: Theme.px(28)
                radius: Theme.radiusPill
                color: anonPillMouse.containsMouse ? Theme.withAlpha(Theme.anonymousAccent, 0.24) : Theme.anonymousSubtle
                Layout.alignment: Qt.AlignVCenter
                Behavior on color { ColorAnimation { duration: Theme.durFast } }

                RowLayout {
                    id: anonRow
                    anchors.centerIn: parent
                    spacing: 5
                    Kirigami.Icon {
                        source: "view-private"
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                        color: Theme.anonymousAccent
                    }
                    Controls.Label {
                        text: i18n("Anonymous")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.DemiBold
                    }
                }

                MouseArea {
                    id: anonPillMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.anonymousBadgeClicked()
                }

                Controls.ToolTip.text: i18n("Anonymous mode active — history is not saved. Click to switch back.")
                Controls.ToolTip.visible: anonPillMouse.containsMouse
                Controls.ToolTip.delay: 300
            }

            // Optional New Playlist pill action (Library / History)
            Rectangle {
                visible: root.showNewPlaylist
                implicitWidth: newPlRow.implicitWidth + Theme.px(20)
                implicitHeight: Theme.px(28)
                radius: Theme.radiusPill
                color: newPlMouse.containsMouse && root.newPlaylistEnabled
                       ? Theme.glassElevated
                       : Theme.glassSurface
                opacity: root.newPlaylistEnabled ? 1.0 : 0.42
                Layout.alignment: Qt.AlignVCenter
                Behavior on color { ColorAnimation { duration: Theme.durFast } }

                RowLayout {
                    id: newPlRow
                    anchors.centerIn: parent
                    spacing: 5
                    Kirigami.Icon {
                        source: "list-add"
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                        color: Theme.textPrimary
                    }
                    Controls.Label {
                        text: i18n("New Playlist")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                    }
                }

                MouseArea {
                    id: newPlMouse
                    anchors.fill: parent
                    enabled: root.newPlaylistEnabled
                    hoverEnabled: true
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: root.newPlaylistRequested()
                }
            }

            // Optional Refresh circular button
            Controls.ToolButton {
                id: refreshBtn
                visible: root.showRefresh
                implicitWidth: Theme.px(30)
                implicitHeight: Theme.px(30)
                padding: 0
                focusPolicy: Qt.NoFocus
                Accessible.name: i18n("Refresh")
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Refresh")
                onClicked: root.refreshRequested()

                background: Rectangle {
                    radius: width / 2
                    color: refreshBtn.hovered ? Theme.glassElevated : Theme.glassSurface
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                contentItem: Item {
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Theme.px(15)
                        height: Theme.px(15)
                        source: "view-refresh"
                        color: Theme.textPrimary
                    }
                }
            }

            Rectangle {
                visible: root.showWindowControls
                Layout.preferredWidth: 1
                Layout.preferredHeight: Theme.px(16)
                Layout.leftMargin: 4
                Layout.rightMargin: 2
                Layout.alignment: Qt.AlignVCenter
                color: Theme.hairline
                opacity: 0.65
            }

            // Integrated frameless window controls
            RowLayout {
                id: windowControlsRow
                objectName: "windowControlsRow"
                visible: root.showWindowControls
                spacing: 4
                Layout.alignment: Qt.AlignVCenter

                Controls.ToolButton {
                    id: winMinBtn
                    objectName: "winMinimizeBtn"
                    implicitWidth: Theme.px(30)
                    implicitHeight: Theme.px(28)
                    padding: 0
                    focusPolicy: Qt.NoFocus
                    Accessible.name: i18n("Minimize window")
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: i18n("Minimize")
                    onClicked: root.minimizeRequested()

                    background: Rectangle {
                        radius: Theme.radiusCard
                        color: winMinBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconSm
                            height: Theme.iconSm
                            source: "window-minimize"
                            color: winMinBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                        }
                    }
                }

                Controls.ToolButton {
                    id: winMaxBtn
                    objectName: "winMaximizeBtn"
                    implicitWidth: Theme.px(30)
                    implicitHeight: Theme.px(28)
                    padding: 0
                    focusPolicy: Qt.NoFocus
                    Accessible.name: root.isMaximized ? i18n("Restore window") : i18n("Maximize window")
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: root.isMaximized ? i18n("Restore") : i18n("Maximize")
                    onClicked: root.maximizeRestoreRequested()

                    background: Rectangle {
                        radius: Theme.radiusCard
                        color: winMaxBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconSm
                            height: Theme.iconSm
                            source: root.isMaximized ? "window-restore" : "window-maximize"
                            color: winMaxBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                        }
                    }
                }

                Controls.ToolButton {
                    id: winCloseBtn
                    objectName: "winCloseBtn"
                    implicitWidth: Theme.px(30)
                    implicitHeight: Theme.px(28)
                    padding: 0
                    focusPolicy: Qt.NoFocus
                    Accessible.name: i18n("Close window")
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: i18n("Close")
                    onClicked: root.closeRequested()

                    background: Rectangle {
                        radius: Theme.radiusCard
                        color: winCloseBtn.hovered ? "#D93848" : "transparent"
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconSm
                            height: Theme.iconSm
                            source: "window-close"
                            color: winCloseBtn.hovered ? "#FFFFFF" : Theme.textSecondary
                        }
                    }
                }
            }
    }
}
