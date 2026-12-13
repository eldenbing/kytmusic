import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

RowLayout {
    id: root

    required property string title
    property string badgeText: ""
    property string actionLabel: ""
    property bool showNavArrows: false
    property bool canScrollLeft: false
    property bool canScrollRight: false

    signal actionClicked()
    signal scrollLeftClicked()
    signal scrollRightClicked()

    spacing: 10

    Controls.Label {
        text: root.title
        color: Theme.textPrimary
        font.pixelSize: Theme.fontHeading
        font.weight: Font.Bold
        elide: Text.ElideRight
        Layout.maximumWidth: Math.max(120, root.width - 200)
    }

    // Pill count / strapline badge
    Rectangle {
        visible: root.badgeText.length > 0
        radius: Theme.radiusPill
        color: Theme.glassSurface
        implicitWidth: badgeLbl.implicitWidth + Theme.px(16)
        implicitHeight: Theme.px(22)
        Layout.alignment: Qt.AlignVCenter

        Controls.Label {
            id: badgeLbl
            anchors.centerIn: parent
            text: root.badgeText
            color: Theme.textSecondary
            font.pixelSize: Theme.fontXs
            font.weight: Font.Medium
        }
    }

    Item { Layout.fillWidth: true }

    // Pill "More" action button
    Rectangle {
        id: actionPill
        visible: root.actionLabel.length > 0
        implicitWidth: actionRow.implicitWidth + Theme.px(20)
        implicitHeight: Theme.px(28)
        radius: Theme.radiusPill
        color: actionArea.containsMouse ? Theme.glassElevated : Theme.glassSurface

        Behavior on color {
            ColorAnimation { duration: Theme.durFast }
        }

        RowLayout {
            id: actionRow
            anchors.centerIn: parent
            spacing: 5

            Controls.Label {
                text: root.actionLabel
                color: actionArea.containsMouse ? Theme.textPrimary : Theme.textSecondary
                font.pixelSize: Theme.fontSm
                font.weight: Font.Medium
            }

            Kirigami.Icon {
                source: "go-next"
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                color: actionArea.containsMouse ? Theme.textPrimary : Theme.textSecondary
            }
        }

        MouseArea {
            id: actionArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.actionClicked()
        }
    }

    // Carousel navigation buttons
    RowLayout {
        visible: root.showNavArrows
        spacing: 6

        Rectangle {
            Layout.preferredWidth: Theme.px(28)
            Layout.preferredHeight: Theme.px(28)
            radius: Theme.radiusPill
            color: leftArea.containsMouse && root.canScrollLeft ? Theme.glassElevated : Theme.glassSurface
            opacity: root.canScrollLeft ? 1.0 : 0.36

            Behavior on color { ColorAnimation { duration: Theme.durFast } }

            Kirigami.Icon {
                anchors.centerIn: parent
                width: Theme.iconSm
                height: Theme.iconSm
                source: "arrow-left"
                color: Theme.textPrimary
            }

            MouseArea {
                id: leftArea
                anchors.fill: parent
                enabled: root.canScrollLeft
                hoverEnabled: true
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: root.scrollLeftClicked()
            }
        }

        Rectangle {
            Layout.preferredWidth: Theme.px(28)
            Layout.preferredHeight: Theme.px(28)
            radius: Theme.radiusPill
            color: rightArea.containsMouse && root.canScrollRight ? Theme.glassElevated : Theme.glassSurface
            opacity: root.canScrollRight ? 1.0 : 0.36

            Behavior on color { ColorAnimation { duration: Theme.durFast } }

            Kirigami.Icon {
                anchors.centerIn: parent
                width: Theme.iconSm
                height: Theme.iconSm
                source: "arrow-right"
                color: Theme.textPrimary
            }

            MouseArea {
                id: rightArea
                anchors.fill: parent
                enabled: root.canScrollRight
                hoverEnabled: true
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: root.scrollRightClicked()
            }
        }
    }
}
