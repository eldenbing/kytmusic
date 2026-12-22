import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

Kirigami.Dialog {
    id: root

    title: i18n("Keyboard Shortcuts")
    preferredWidth: Math.min(Theme.px(580), parent ? parent.width - 48 : Theme.px(580))
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    component ShortcutSection: ColumnLayout {
        id: sec
        property string heading: ""
        property var items: []

        Layout.fillWidth: true
        spacing: Theme.px(6)

        Controls.Label {
            Layout.fillWidth: true
            text: sec.heading.toUpperCase()
            color: Theme.accent
            font.pixelSize: Theme.fontXs
            font.weight: Font.Bold
            font.letterSpacing: 0.9
        }

        Repeater {
            model: sec.items
            delegate: Rectangle {
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: rowLay.implicitHeight + Theme.px(12)
                radius: Theme.radiusControl
                color: Theme.bgSurface

                RowLayout {
                    id: rowLay
                    anchors.fill: parent
                    anchors.leftMargin: Theme.px(12)
                    anchors.rightMargin: Theme.px(12)
                    spacing: Theme.px(12)

                    Controls.Label {
                        Layout.fillWidth: true
                        text: modelData.label
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        spacing: Theme.px(4)
                        Repeater {
                            model: modelData.keys
                            delegate: Rectangle {
                                required property string modelData
                                implicitWidth: Math.max(Theme.px(28), keyLbl.implicitWidth + Theme.px(14))
                                implicitHeight: Theme.px(24)
                                radius: Theme.radiusControl
                                color: Theme.bgElevated
                                border.width: 1
                                border.color: Theme.hairline

                                Controls.Label {
                                    id: keyLbl
                                    anchors.centerIn: parent
                                    text: modelData
                                    color: Theme.textPrimary
                                    font.pixelSize: Theme.fontXs
                                    font.weight: Font.DemiBold
                                    font.family: "monospace"
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    ColumnLayout {
        spacing: Theme.px(16)

        Controls.Label {
            Layout.fillWidth: true
            text: i18n("Control playback, volume, lyrics, and navigation without leaving the keyboard. Shortcuts automatically pause while typing in text inputs.")
            color: Theme.textSecondary
            font.pixelSize: Theme.fontSm
            wrapMode: Text.WordWrap
        }

        ShortcutSection {
            heading: i18n("Playback")
            items: [
                { label: i18n("Play / Pause"), keys: ["Space"] },
                { label: i18n("Seek backward / forward 5 seconds"), keys: ["←", "→"] },
                { label: i18n("Volume up / down 5%"), keys: ["↑", "↓"] },
                { label: i18n("Mute / Unmute"), keys: ["M"] },
                { label: i18n("Like / Unlike current track"), keys: ["L"] },
                { label: i18n("Toggle Shuffle"), keys: ["S"] },
                { label: i18n("Cycle Repeat (Off → All → One)"), keys: ["R"] }
            ]
        }

        ShortcutSection {
            heading: i18n("Navigation & Couch Mode")
            items: [
                { label: i18n("Toggle Now Playing sheet"), keys: ["N"] },
                { label: i18n("Toggle Fullscreen / Couch Lyrics Mode"), keys: ["F", "F11"] },
                { label: i18n("Exit Fullscreen or close Now Playing"), keys: ["Esc"] },
                { label: i18n("Navigate back"), keys: ["Alt+←", "Mouse Back"] },
                { label: i18n("Navigate forward"), keys: ["Alt+→", "Mouse Fwd"] }
            ]
        }

        ShortcutSection {
            heading: i18n("Search & Help")
            items: [
                { label: i18n("Jump to Search"), keys: ["Ctrl+K", "Ctrl+F"] },
                { label: i18n("Show or hide this cheat sheet"), keys: ["?", "F1"] }
            ]
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.hairline
            opacity: 0.7
        }

        Controls.CheckBox {
            Layout.fillWidth: true
            text: i18n("Enable single-key keyboard shortcuts")
            font.pixelSize: Theme.fontBody
            checked: ytmSettings.enableKeyboardShortcuts
            onToggled: {
                ytmSettings.enableKeyboardShortcuts = checked
                ytmSettings.save()
            }
        }
    }
}
