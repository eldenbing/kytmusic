import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

ColumnLayout {
    id: root

    required property string title
    required property string strapline
    required property string browseId
    required property string params
    required property bool isTrackShelf
    required property var items

    signal openBrowse(string browseId, string params)
    signal itemActivated(var item)
    signal openTrackContextMenu(var item)

    spacing: 14

    NumberAnimation {
        id: scrollAnim
        target: carousel
        property: "contentX"
        duration: 240
        easing.type: Theme.easeStandard
    }

    SectionHeader {
        Layout.fillWidth: true
        Layout.leftMargin: 28
        Layout.rightMargin: 28
        title: root.title
        badgeText: root.strapline.length > 0
                   ? root.strapline
                   : ((root.items && root.items.length > 0) ? String(root.items.length) : "")
        actionLabel: root.browseId.length > 0 ? i18n("More") : ""
        showNavArrows: !root.isTrackShelf
        canScrollLeft: carousel.contentX > 2
        canScrollRight: carousel.contentX < Math.max(0, carousel.contentWidth - carousel.width - 2)
        onActionClicked: root.openBrowse(root.browseId, root.params)
        onScrollLeftClicked: {
            scrollAnim.stop()
            scrollAnim.to = Math.max(0, carousel.contentX - 420)
            scrollAnim.start()
        }
        onScrollRightClicked: {
            scrollAnim.stop()
            scrollAnim.to = Math.min(Math.max(0, carousel.contentWidth - carousel.width), carousel.contentX + 420)
            scrollAnim.start()
        }
    }

    // Compact interactive rows for quick-picks / song shelves
    ColumnLayout {
        visible: root.isTrackShelf
        Layout.fillWidth: true
        Layout.leftMargin: 28
        Layout.rightMargin: 28
        spacing: 4

        Repeater {
            model: root.isTrackShelf ? root.items : []
            delegate: Item {
                id: shelfRow
                required property var modelData
                readonly property bool isRowHovered: shelfHover.hovered && Theme.hoveredTrackDelegate === shelfRow

                Layout.fillWidth: true
                implicitHeight: Theme.trackRowHeight

                HoverHandler {
                    id: shelfHover
                    onHoveredChanged: {
                        if (hovered) {
                            Theme.hoveredTrackDelegate = shelfRow
                        } else if (Theme.hoveredTrackDelegate === shelfRow) {
                            Theme.hoveredTrackDelegate = null
                        }
                    }
                }

                onVisibleChanged: {
                    if (!visible && Theme.hoveredTrackDelegate === shelfRow) {
                        Theme.hoveredTrackDelegate = null
                    }
                }

                Component.onDestruction: {
                    if (Theme.hoveredTrackDelegate === shelfRow) {
                        Theme.hoveredTrackDelegate = null
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radiusNav
                    color: shelfRow.isRowHovered ? Theme.hoverOverlayStrong : Theme.bgCard
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                MouseArea {
                    anchors.fill: parent
                    z: 0
                    hoverEnabled: false
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.itemActivated(shelfRow.modelData)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.px(8)
                    z: 1
                    spacing: Theme.px(12)

                    RoundedImage {
                        Layout.preferredWidth: Theme.px(40)
                        Layout.preferredHeight: Theme.px(40)
                        Layout.minimumWidth: Theme.px(40)
                        Layout.minimumHeight: Theme.px(40)
                        Layout.alignment: Qt.AlignVCenter
                        radius: Theme.radiusControl
                        maxDecodeSize: 96
                        source: shelfRow.modelData.imageSource || ""
                        fallbackIcon: "media-optical"
                        fallbackIconSize: Theme.iconLg
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            Layout.fillWidth: true
                            text: shelfRow.modelData.title || ""
                            color: Theme.textPrimary
                            font.pixelSize: Theme.fontBody
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            text: shelfRow.modelData.subtitle || ""
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSm
                            elide: Text.ElideRight
                        }
                    }

                    Controls.Label {
                        visible: (shelfRow.modelData.durationText || "").length > 0
                        text: shelfRow.modelData.durationText || ""
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSm
                    }

                    Controls.ToolButton {
                        id: shelfMenuBtn
                        flat: true
                        hoverEnabled: true
                        padding: 0
                        implicitWidth: Theme.px(28)
                        implicitHeight: Theme.px(28)
                        focusPolicy: Qt.NoFocus
                        Accessible.name: i18n("More options")
                        onClicked: root.openTrackContextMenu(shelfRow.modelData)

                        background: Rectangle {
                            radius: Theme.radiusPill
                            color: shelfMenuBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }
                        contentItem: Item {
                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Theme.iconMd
                                height: Theme.iconMd
                                source: "overflow-menu"
                                color: shelfMenuBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                            }
                        }
                    }
                }
            }
        }
    }

    // Horizontal card carousel
    ListView {
        id: carousel
        visible: !root.isTrackShelf
        Layout.fillWidth: true
        Layout.leftMargin: 24
        Layout.rightMargin: 24
        Layout.preferredHeight: (root.items && root.items.length > 0 && root.items[0].kind === "mood")
                                ? (Theme.moodCardHeight + Theme.px(8))
                                : (Theme.cardHeight + Theme.px(12))
        orientation: ListView.Horizontal
        spacing: 16
        topMargin: 4
        bottomMargin: 4
        leftMargin: 4
        rightMargin: 4
        cacheBuffer: 480
        clip: true
        model: root.isTrackShelf ? [] : root.items

        delegate: MediaCard {
            required property var modelData
            itemData: modelData
            onClickedItem: function(item) { root.itemActivated(item) }
        }
    }
}
