import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.Dialog {
    id: root

    title: i18n("10-Band Audio Equalizer")
    preferredWidth: Kirigami.Units.gridUnit * 36
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    readonly property var freqLabels: ["31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"]
    readonly property var presets: ["Flat", "Bass Boost", "Rock", "Electronic", "Vocal", "Custom"]

    ColumnLayout {
        spacing: Kirigami.Units.mediumSpacing

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.mediumSpacing

            Controls.Label {
                text: i18n("Preset:")
                font.bold: true
            }

            Controls.ComboBox {
                model: root.presets
                currentIndex: Math.max(0, root.presets.indexOf(mpvController.equalizerPreset))
                onActivated: function(idx) {
                    const p = root.presets[idx]
                    if (p !== "Custom") {
                        mpvController.applyEqualizerPreset(p)
                    }
                }
            }

            Item { Layout.fillWidth: true }

            Controls.CheckBox {
                text: i18n("Loudness Normalization")
                checked: mpvController.loudnessNormalization
                onToggled: mpvController.setLoudnessNormalization(checked)
            }

            Controls.Button {
                text: i18n("Reset")
                icon.name: "edit-reset"
                onClicked: mpvController.applyEqualizerPreset("Flat")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 13
            spacing: Kirigami.Units.smallSpacing

            Repeater {
                model: 10
                delegate: ColumnLayout {
                    required property int index
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 4

                    Controls.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: {
                            const val = mpvController.equalizerBands[index] || 0
                            return (val > 0 ? "+" : "") + val.toFixed(1)
                        }
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                    }

                    Controls.Slider {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.fillHeight: true
                        orientation: Qt.Vertical
                        from: -12.0
                        to: 12.0
                        stepSize: 0.5
                        value: mpvController.equalizerBands[index] || 0.0
                        onMoved: mpvController.setEqualizerBand(index, value)
                    }

                    Controls.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: root.freqLabels[index]
                        opacity: 0.7
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                    }
                }
            }
        }
    }
}
