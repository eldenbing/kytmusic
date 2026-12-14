import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Kirigami.ScrollablePage {
    id: root

    title: i18n("Home")
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0

    background: Rectangle { color: Theme.bgCanvas }

    signal openBrowse(string browseId, string params)

    actions: [
        Kirigami.Action {
            text: i18n("Refresh")
            icon.name: "view-refresh"
            onTriggered: appController.loadHome()
        }
    ]

    ListView {
        id: homeList
        clip: true
        topMargin: 16
        bottomMargin: 24
        spacing: 28
        cacheBuffer: 480
        model: appController.homeModel

        header: Item {
            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: homeHeaderCol.implicitHeight
            height: implicitHeight

            ColumnLayout {
                id: homeHeaderCol
                width: parent.width
                spacing: 28

                // Mood / Genre Filter Chips (borderless pill style)
                Flow {
                    visible: appController.homeChips.length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    spacing: 8

                    Repeater {
                        model: appController.homeChips
                        delegate: Item {
                            id: chipItem
                            required property var modelData
                            readonly property bool selected: modelData.isSelected === true

                            implicitWidth: chipLbl.implicitWidth + 28
                            implicitHeight: 32

                            Rectangle {
                                anchors.fill: parent
                                radius: Theme.radiusPill
                                color: chipItem.selected
                                       ? Theme.accent
                                       : (chipMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface)
                                Behavior on color { ColorAnimation { duration: Theme.durFast } }
                            }

                            Controls.Label {
                                id: chipLbl
                                anchors.centerIn: parent
                                text: modelData.title || ""
                                color: chipItem.selected
                                       ? Theme.onAccent
                                       : (chipMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                                font.pixelSize: Theme.fontSm
                                font.weight: chipItem.selected ? Font.DemiBold : Font.Medium
                            }

                            MouseArea {
                                id: chipMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appController.loadHome(chipItem.selected ? "" : (modelData.params || ""))
                            }
                        }
                    }
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    type: Kirigami.MessageType.Error
                    visible: appController.homeError.length > 0
                    text: appController.homeError
                    actions: [
                        Kirigami.Action {
                            text: i18n("Retry")
                            icon.name: "view-refresh"
                            onTriggered: appController.loadHome()
                        }
                    ]
                }

                // Initial Skeleton Loading State (lazy-instantiated only while loading)
                Loader {
                    id: homeSkeletonLoader
                    active: appController.homeLoading && appController.homeModel.count === 0
                    visible: active
                    Layout.fillWidth: true

                    sourceComponent: ColumnLayout {
                        width: homeSkeletonLoader.width
                        spacing: 28

                        Repeater {
                            model: 2
                            delegate: ColumnLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: 28
                                Layout.rightMargin: 28
                                spacing: 14

                                RowLayout {
                                    spacing: 10
                                    SkeletonBlock { Layout.preferredWidth: 190; Layout.preferredHeight: 22; radius: Theme.radiusControl }
                                    SkeletonBlock { Layout.preferredWidth: 56; Layout.preferredHeight: 22; radius: Theme.radiusPill }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    clip: true

                                    Repeater {
                                        model: 6
                                        delegate: ColumnLayout {
                                            Layout.preferredWidth: 168
                                            Layout.minimumWidth: 168
                                            spacing: 8
                                            SkeletonBlock { Layout.preferredWidth: 168; Layout.preferredHeight: 168; radius: Theme.radiusCard }
                                            SkeletonBlock { Layout.preferredWidth: 132; Layout.preferredHeight: 13 }
                                            SkeletonBlock { Layout.preferredWidth: 96; Layout.preferredHeight: 11 }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Item {
                    Layout.preferredHeight: (appController.homeChips.length > 0
                                             || appController.homeError.length > 0
                                             || homeSkeletonLoader.active) && appController.homeModel.count > 0 ? 0 : 0
                    visible: false
                }
            }
        }

        delegate: ShelfCarousel {
            width: ListView.view ? ListView.view.width : root.width
            onOpenBrowse: function(bId, p) { root.openBrowse(bId, p) }
            onItemActivated: function(item) { appController.playShelfItem(item) }
            onOpenTrackContextMenu: function(item) { appController.playNextFromMap(item) }
        }

        footer: Item {
            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: homeFooterCol.implicitHeight
            height: implicitHeight

            ColumnLayout {
                id: homeFooterCol
                width: parent.width
                spacing: 20

                Item {
                    Layout.preferredHeight: ((appController.hasMoreHome && !appController.homeLoading)
                                             || (appController.homeLoading && appController.homeModel.count > 0)
                                             || (appController.homeModel.count === 0 && !appController.homeLoading && appController.homeError.length === 0))
                                            ? 12 : 0
                }

                // Pill "Load More" button
                Item {
                    visible: appController.hasMoreHome && !appController.homeLoading
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: loadMoreRow.implicitWidth + 28
                    implicitHeight: 36

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radiusPill
                        color: loadMoreMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    }

                    RowLayout {
                        id: loadMoreRow
                        anchors.centerIn: parent
                        spacing: 8
                        Kirigami.Icon {
                            source: "list-add"
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                            color: Theme.textPrimary
                        }
                        Controls.Label {
                            text: i18n("Load More")
                            color: Theme.textPrimary
                            font.pixelSize: Theme.fontBody
                            font.weight: Font.Medium
                        }
                    }

                    MouseArea {
                        id: loadMoreMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: appController.loadMoreHome()
                    }
                }

                Controls.BusyIndicator {
                    visible: appController.homeLoading && appController.homeModel.count > 0
                    running: visible && (!Window.window || Window.window.visible)
                    Layout.alignment: Qt.AlignHCenter
                }

                Kirigami.PlaceholderMessage {
                    Layout.fillWidth: true
                    Layout.margins: 48
                    visible: appController.homeModel.count === 0 && !appController.homeLoading && appController.homeError.length === 0
                    icon.name: "network-disconnect"
                    text: i18n("Unable to load Home feed")
                    helpfulAction: Kirigami.Action {
                        text: i18n("Retry")
                        icon.name: "view-refresh"
                        onTriggered: appController.loadHome()
                    }
                }
            }
        }
    }
}
