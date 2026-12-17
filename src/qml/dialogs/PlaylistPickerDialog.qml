import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

Kirigami.Dialog {
    id: root

    property var targetTrack: ({})
    property string targetVideoId: ""
    property string targetTrackTitle: ""

    property string pendingDuplicatePlaylistId: ""
    property string pendingDuplicatePlaylistTitle: ""

    title: i18n("Add to Playlist")
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    onOpened: {
        pendingDuplicatePlaylistId = ""
        pendingDuplicatePlaylistTitle = ""
        const trackArg = (targetTrack && (targetTrack.videoId || "").length > 0)
                         ? targetTrack
                         : ({ videoId: targetVideoId, title: targetTrackTitle })
        appController.preparePlaylistPickerForTrack(trackArg)
    }

    ColumnLayout {
        spacing: Kirigami.Units.mediumSpacing

        Controls.Label {
            Layout.fillWidth: true
            text: root.targetTrackTitle
            font.bold: true
            elide: Text.ElideRight
        }

        // Duplicate warning confirmation banner
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            visible: root.pendingDuplicatePlaylistId.length > 0
            text: i18n("\"%1\" is already in \"%2\". Add a duplicate anyway?",
                       root.targetTrackTitle,
                       root.pendingDuplicatePlaylistTitle)
            actions: [
                Kirigami.Action {
                    text: i18n("Add Anyway")
                    icon.name: "list-add"
                    onTriggered: {
                        appController.addTrackToPlaylist(root.pendingDuplicatePlaylistId, root.targetVideoId)
                        root.pendingDuplicatePlaylistId = ""
                        root.close()
                    }
                },
                Kirigami.Action {
                    text: i18n("Skip")
                    icon.name: "dialog-cancel"
                    onTriggered: {
                        root.pendingDuplicatePlaylistId = ""
                        root.pendingDuplicatePlaylistTitle = ""
                    }
                }
            ]
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            Controls.TextField {
                id: newNameField
                Layout.fillWidth: true
                placeholderText: i18n("Create new playlist…")
            }

            Controls.Button {
                text: i18n("Create")
                icon.name: "list-add"
                enabled: newNameField.text.trim().length > 0
                onClicked: {
                    appController.createPlaylist(newNameField.text, "", "PRIVATE", root.targetVideoId)
                    newNameField.text = ""
                    root.close()
                }
            }
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 15

            ListView {
                model: appController.pickerPlaylists
                clip: true
                spacing: 2

                delegate: Controls.ItemDelegate {
                    id: plDelegate
                    required property var modelData
                    width: ListView.view.width
                    onClicked: {
                        const plId = modelData.rawPlaylistId || ""
                        if (modelData.alreadyContains === true) {
                            root.pendingDuplicatePlaylistId = plId
                            root.pendingDuplicatePlaylistTitle = modelData.title || ""
                        } else {
                            appController.addTrackToPlaylist(plId, root.targetVideoId)
                            root.close()
                        }
                    }

                    contentItem: RowLayout {
                        spacing: 10

                        Kirigami.Icon {
                            source: "view-media-playlist"
                            Layout.preferredWidth: Theme.iconMd
                            Layout.preferredHeight: Theme.iconMd
                            color: Theme.textSecondary
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            text: plDelegate.modelData.title || ""
                            color: Theme.textPrimary
                            font.pixelSize: Theme.fontBody
                            elide: Text.ElideRight
                        }

                        Controls.BusyIndicator {
                            visible: plDelegate.modelData.checking === true
                            running: visible && root.opened
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
                        }

                        Rectangle {
                            visible: plDelegate.modelData.alreadyContains === true
                            radius: Theme.radiusPill
                            color: Theme.accentSubtle
                            implicitWidth: dupLbl.implicitWidth + 14
                            implicitHeight: 20

                            Controls.Label {
                                id: dupLbl
                                anchors.centerIn: parent
                                text: i18n("Already in playlist")
                                color: Theme.accent
                                font.pixelSize: Theme.fontXs
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }
        }
    }
}
