import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.Dialog {
    id: root

    property string targetVideoId: ""
    property string targetTrackTitle: ""

    title: i18n("Add to Playlist")
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    onOpened: appController.refreshUserPlaylists()

    ColumnLayout {
        spacing: Kirigami.Units.mediumSpacing

        Controls.Label {
            Layout.fillWidth: true
            text: root.targetTrackTitle
            font.bold: true
            elide: Text.ElideRight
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
            Layout.preferredHeight: Kirigami.Units.gridUnit * 14

            ListView {
                model: appController.userPlaylists
                clip: true
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    text: modelData.title || ""
                    icon.name: "view-media-playlist"
                    onClicked: {
                        appController.addTrackToPlaylist(modelData.rawPlaylistId, root.targetVideoId)
                        root.close()
                    }
                }
            }
        }
    }
}
