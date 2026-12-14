import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.Dialog {
    id: root

    property bool showAdvanced: false

    title: i18n("Connect Your YouTube Music Account")
    preferredWidth: Kirigami.Units.gridUnit * 32
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    onOpened: {
        authManager.clearError()
        authManager.refreshDetectedBrowsers()
        accountSlotCombo.currentIndex = 0
        showAdvanced = false
    }

    Connections {
        target: authManager
        function onSignInSucceeded() {
            headersInput.text = ""
            labelInput.text = ""
            root.close()
            if (typeof applicationWindow === "function" && applicationWindow()) {
                applicationWindow().showPassiveNotification(i18n("Signed in to YouTube Music as %1", authManager.activeAccountLabel))
            }
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        // Friendly intro banner
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.mediumSpacing

            Kirigami.Icon {
                source: "org.kde.kytmusic"
                Layout.preferredWidth: Kirigami.Units.iconSizes.large
                Layout.preferredHeight: Kirigami.Units.iconSizes.large
                Layout.minimumWidth: Layout.preferredWidth
                Layout.minimumHeight: Layout.preferredHeight
                Layout.alignment: Qt.AlignTop
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Controls.Label {
                    Layout.fillWidth: true
                    text: i18n("One-click browser sign-in")
                    font.bold: true
                }

                Controls.Label {
                    Layout.fillWidth: true
                    text: i18n("KytMusic can read your existing YouTube Music session from your web browser and save it securely in KDE Wallet. No password typing needed.")
                    wrapMode: Text.WordWrap
                    opacity: 0.78
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                }
            }
        }

        // Step 1: Open YouTube Music in browser
        Rectangle {
            Layout.fillWidth: true
            radius: Kirigami.Units.cornerRadius
            color: Kirigami.Theme.alternateBackgroundColor
            implicitHeight: step1Row.implicitHeight + Kirigami.Units.mediumSpacing * 2

            RowLayout {
                id: step1Row
                anchors.fill: parent
                anchors.margins: Kirigami.Units.mediumSpacing
                spacing: Kirigami.Units.mediumSpacing

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Controls.Label {
                        Layout.fillWidth: true
                        text: i18n("1. Make sure you're signed in to YouTube Music")
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }

                    Controls.Label {
                        Layout.fillWidth: true
                        text: i18n("If you already use YouTube Music in your browser, you can skip straight to Step 2.")
                        opacity: 0.72
                        wrapMode: Text.WordWrap
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                    }
                }

                Controls.Button {
                    text: i18n("Open YouTube Music")
                    icon.name: "internet-web-browser"
                    onClicked: Qt.openUrlExternally("https://music.youtube.com")
                }
            }
        }

        // Step 2: Pick a browser
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            Controls.Label {
                Layout.fillWidth: true
                text: i18n("2. Choose the browser you use")
                font.bold: true
            }

            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing

                Repeater {
                    model: authManager.detectedBrowsers
                    delegate: Controls.Button {
                        required property int index
                        required property var modelData
                        text: modelData.displayName || modelData.id
                        icon.name: modelData.iconName || "internet-web-browser"
                        highlighted: index === 0
                        enabled: !authManager.busy
                        onClicked: authManager.signInFromBrowser(
                                       modelData.id,
                                       modelData.profilePath || "",
                                       modelData.displayName || "",
                                       accountSlotCombo.currentIndex - 1)
                    }
                }
            }

            Controls.Label {
                visible: authManager.detectedBrowsers.length === 0
                Layout.fillWidth: true
                text: i18n("No supported desktop browsers were detected automatically. Open the manual option below to paste a session.")
                wrapMode: Text.WordWrap
                opacity: 0.75
                font.pointSize: Kirigami.Theme.smallFont.pointSize
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing

                Controls.Label {
                    text: i18n("Google account in browser:")
                    opacity: 0.8
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                }

                Controls.ComboBox {
                    id: accountSlotCombo
                    Layout.fillWidth: true
                    enabled: !authManager.busy
                    model: [
                        i18n("Auto-detect active account (Recommended)"),
                        i18n("Account #1 (authuser=0)"),
                        i18n("Account #2 (authuser=1)"),
                        i18n("Account #3 (authuser=2)"),
                        i18n("Account #4 (authuser=3)")
                    ]
                }
            }
        }

        // Busy indicator
        RowLayout {
            visible: authManager.busy
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            Controls.BusyIndicator {
                visible: authManager.busy
                running: visible && root.opened
                Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                Layout.preferredHeight: Kirigami.Units.iconSizes.medium
            }

            Controls.Label {
                Layout.fillWidth: true
                text: authManager.busyMessage
                wrapMode: Text.WordWrap
            }
        }

        // Friendly error banner
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            visible: authManager.lastError.length > 0 && !authManager.busy
            text: authManager.lastError
        }

        Kirigami.Separator {
            Layout.fillWidth: true
        }

        // Collapsible Advanced Manual Section
        Controls.Button {
            Layout.fillWidth: true
            flat: true
            icon.name: root.showAdvanced ? "arrow-down" : "arrow-right"
            text: i18n("Having trouble? Sign in manually (Advanced)")
            onClicked: root.showAdvanced = !root.showAdvanced
        }

        ColumnLayout {
            visible: root.showAdvanced
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            Controls.Label {
                Layout.fillWidth: true
                text: i18n("In your browser on music.youtube.com, press F12 → Network tab, click any 'browse' or 'next' request, right-click → Copy → Copy Request Headers (or Copy as cURL), and paste below:")
                wrapMode: Text.WordWrap
                opacity: 0.78
                font.pointSize: Kirigami.Theme.smallFont.pointSize
            }

            Controls.TextField {
                id: labelInput
                Layout.fillWidth: true
                placeholderText: i18n("Account name (optional, e.g. Personal)")
            }

            Controls.ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 7

                Controls.TextArea {
                    id: headersInput
                    wrapMode: TextEdit.WrapAnywhere
                    placeholderText: i18n("Paste copied headers or cURL command here…")
                }
            }

            Controls.Button {
                Layout.alignment: Qt.AlignRight
                text: i18n("Save Manual Sign-In")
                icon.name: "dialog-ok-apply"
                enabled: headersInput.text.trim().length > 0 && !authManager.busy
                onClicked: authManager.importAccountFromHeaders(labelInput.text, headersInput.text)
            }
        }
    }
}
