import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "../components"

Kirigami.Dialog {
    id: root

    title: i18n("Switch Track Version")
    preferredWidth: Math.min(Theme.px(620), Math.max(460, Theme.px(560)))
    padding: Theme.px(16)
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: Theme.px(12)

        // Source track header
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Controls.Label {
                Layout.fillWidth: true
                text: appController.versionSourceTrack.title || ""
                color: Theme.textPrimary
                font.pixelSize: Theme.fontSubhead
                font.weight: Font.Bold
                elide: Text.ElideRight
            }

            Controls.Label {
                Layout.fillWidth: true
                text: {
                    const artist = appController.versionSourceTrack.artistDisplay || ""
                    const kindStr = appController.versionSourceTrack.isVideo === true ? i18n("Video") : i18n("Audio")
                    const expStr = appController.versionSourceTrack.isExplicit === true ? i18n("Explicit") : i18n("Clean / Unbadged")
                    return artist.length > 0 ? (artist + " • " + kindStr + " • " + expStr) : (kindStr + " • " + expStr)
                }
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSm
                elide: Text.ElideRight
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: appController.trackVersionsError.length > 0
            text: appController.trackVersionsError
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.px(360)
            radius: Theme.radiusNav
            color: Theme.bgCanvas
            border.width: 1
            border.color: Theme.border
            clip: true

            Controls.BusyIndicator {
                anchors.centerIn: parent
                visible: appController.trackVersionsLoading
                running: visible && root.opened
            }

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Theme.px(32)
                visible: !appController.trackVersionsLoading
                         && appController.trackVersions.length === 0
                         && appController.trackVersionsError.length === 0
                icon.name: "edit-find"
                text: i18n("No alternate versions found")
            }

            ListView {
                id: versionsList
                anchors.fill: parent
                anchors.margins: Theme.px(6)
                spacing: Theme.px(4)
                clip: true
                visible: !appController.trackVersionsLoading && appController.trackVersions.length > 0
                model: appController.trackVersions

                delegate: Item {
                    id: verRow
                    required property var modelData
                    readonly property bool isCurrent: modelData.isCurrentSource === true
                    readonly property bool isExp: modelData.isExplicit === true
                    readonly property bool isVid: modelData.isVideo === true

                    width: ListView.view ? ListView.view.width : 400
                    implicitHeight: Theme.px(60)

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radiusCard
                        color: verRow.isCurrent
                               ? Theme.accentSubtle
                               : (verMouse.containsMouse ? Theme.hoverOverlayStrong : Theme.bgSurface)
                        border.width: 1
                        border.color: verRow.isCurrent
                                      ? Theme.accentOutline
                                      : (verMouse.containsMouse ? Theme.borderStrong : Theme.border)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.px(8)
                        spacing: Theme.px(10)

                        RoundedImage {
                            Layout.preferredWidth: Theme.px(42)
                            Layout.preferredHeight: Theme.px(42)
                            Layout.minimumWidth: Theme.px(42)
                            Layout.minimumHeight: Theme.px(42)
                            Layout.alignment: Qt.AlignVCenter
                            radius: Theme.radiusControl
                            maxDecodeSize: 96
                            source: verRow.modelData.imageSource || ""
                            fallbackIcon: "media-optical"
                            fallbackIconSize: Theme.iconLg
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Controls.Label {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: verRow.modelData.title || ""
                                    color: verRow.isCurrent ? Theme.accent : Theme.textPrimary
                                    font.pixelSize: Theme.fontBody
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }

                                // Explicit badge
                                Rectangle {
                                    visible: verRow.isExp
                                    radius: Theme.radiusControl
                                    color: Theme.bgElevated
                                    border.width: 1
                                    border.color: Theme.borderStrong
                                    implicitWidth: verExpLbl.implicitWidth + 8
                                    implicitHeight: verExpLbl.implicitHeight + 2

                                    Controls.Label {
                                        id: verExpLbl
                                        anchors.centerIn: parent
                                        text: "E"
                                        color: Theme.textSecondary
                                        font.weight: Font.Bold
                                        font.pixelSize: Theme.px(10)
                                    }
                                }

                                // Audio / Video pill
                                Rectangle {
                                    radius: Theme.radiusPill
                                    color: verRow.isVid ? Theme.bgElevated : Theme.accentSubtle
                                    border.width: 1
                                    border.color: verRow.isVid ? Theme.borderStrong : Theme.accentOutline
                                    implicitWidth: kindLbl.implicitWidth + Theme.px(12)
                                    implicitHeight: kindLbl.implicitHeight + Theme.px(4)

                                    Controls.Label {
                                        id: kindLbl
                                        anchors.centerIn: parent
                                        text: verRow.isVid ? i18n("Video") : i18n("Audio")
                                        color: verRow.isVid ? Theme.textMuted : Theme.accent
                                        font.pixelSize: Theme.px(10)
                                        font.weight: Font.DemiBold
                                    }
                                }

                                // Current pill
                                Rectangle {
                                    visible: verRow.isCurrent
                                    radius: Theme.radiusPill
                                    color: Theme.accent
                                    implicitWidth: curLbl.implicitWidth + Theme.px(12)
                                    implicitHeight: curLbl.implicitHeight + Theme.px(4)

                                    Controls.Label {
                                        id: curLbl
                                        anchors.centerIn: parent
                                        text: i18n("Current")
                                        color: Theme.onAccent
                                        font.pixelSize: Theme.px(10)
                                        font.weight: Font.Bold
                                    }
                                }
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                text: {
                                    const artist = verRow.modelData.artistDisplay || ""
                                    const album = verRow.modelData.albumTitle || ""
                                    if (artist.length > 0 && album.length > 0) return artist + " • " + album
                                    return artist.length > 0 ? artist : album
                                }
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontSm
                                elide: Text.ElideRight
                            }
                        }

                        Controls.Label {
                            Layout.alignment: Qt.AlignVCenter
                            text: verRow.modelData.durationText || ""
                            color: Theme.textMuted
                            font.pixelSize: Theme.fontSm
                        }
                    }

                    MouseArea {
                        id: verMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            appController.selectTrackVersion(appController.versionSourceTrack,
                                                             verRow.modelData,
                                                             rememberCheck.checked)
                            root.close()
                        }
                    }
                }
            }
        }

        Controls.CheckBox {
            id: rememberCheck
            Layout.fillWidth: true
            checked: true
            text: i18n("Remember this version for this track")
            font.pixelSize: Theme.fontBody
        }
    }
}
