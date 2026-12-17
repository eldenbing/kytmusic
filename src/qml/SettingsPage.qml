import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

Kirigami.ScrollablePage {
    id: root

    title: i18n("Settings")
    leftPadding: Theme.px(24)
    rightPadding: Theme.px(24)
    topPadding: Theme.px(24)
    bottomPadding: Theme.px(32)

    readonly property int labelColWidth: Theme.px(150)
    readonly property string currentLyricsStyle: (ytmSettings.lyricsStyle === "karaoke"
                                                  || ytmSettings.lyricsStyle === "editorial")
                                                 ? ytmSettings.lyricsStyle
                                                 : "spotlight"
    readonly property string currentThemePreset: (ytmSettings.themePreset === "neutral-charcoal"
                                                  || ytmSettings.themePreset === "oled-black"
                                                  || ytmSettings.themePreset === "native-kde")
                                                 ? ytmSettings.themePreset
                                                 : "adaptive-glass"
    readonly property string currentAccentMode: (ytmSettings.accentMode === "system"
                                                 || ytmSettings.accentMode === "custom")
                                                ? ytmSettings.accentMode
                                                : "dynamic"
    readonly property string currentDefaultSearchFilter: ytmSettings.defaultSearchFilter === "songs"
                                                         ? "songs"
                                                         : "all"

    background: Rectangle { color: Theme.bgCanvas }

    signal openAuthDialog()
    signal openEqualizer()
    signal openShortcutsDialog()

    component SettingsCard: Rectangle {
        id: card
        property string heading: ""
        default property alias body: cardCol.data

        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.maximumWidth: Math.max(760, Theme.px(780))
        Layout.alignment: Qt.AlignHCenter
        implicitHeight: outerCol.implicitHeight + Theme.px(36)
        radius: 14
        color: Theme.bgSurface
        border.width: Theme.isOled ? 1 : 0
        border.color: Theme.hairline
        clip: true

        ColumnLayout {
            id: outerCol
            anchors.fill: parent
            anchors.margins: Theme.px(18)
            spacing: Theme.px(16)

            Controls.Label {
                visible: card.heading.length > 0
                Layout.fillWidth: true
                text: card.heading.toUpperCase()
                color: Theme.textMuted
                font.pixelSize: Theme.fontXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.9
            }

            ColumnLayout {
                id: cardCol
                Layout.fillWidth: true
                spacing: Theme.px(12)
            }
        }
    }

    ColumnLayout {
        spacing: Theme.px(18)

        // Appearance Section
        SettingsCard {
            heading: i18n("Appearance")

            // Theme Preset Picker
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: Theme.px(6)
                    text: i18n("Theme Preset")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                GridLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    columns: root.width > Theme.px(740) ? 4 : 2
                    columnSpacing: Theme.px(10)
                    rowSpacing: Theme.px(10)

                    Repeater {
                        model: [
                            {
                                presetId: "adaptive-glass",
                                title: i18n("Adaptive Glass"),
                                subtitle: i18n("Soft ambient tint"),
                                bgSide: "#0E0E10",
                                bgCanvas: "#121214",
                                bgCard: "#1E1E24",
                                dotColor: Theme.ambientColor,
                                borderCol: "transparent",
                                previewText: "#F5F5F7"
                            },
                            {
                                presetId: "neutral-charcoal",
                                title: i18n("Neutral Charcoal"),
                                subtitle: i18n("True neutral dark"),
                                bgSide: "#0B0B0C",
                                bgCanvas: "#121214",
                                bgCard: "#1A1A1D",
                                dotColor: "#A1A1AA",
                                borderCol: "transparent",
                                previewText: "#F5F5F7"
                            },
                            {
                                presetId: "oled-black",
                                title: i18n("OLED Black"),
                                subtitle: i18n("Pure pitch black"),
                                bgSide: "#000000",
                                bgCanvas: "#000000",
                                bgCard: "#0D0D0F",
                                dotColor: "#FFFFFF",
                                borderCol: "#26262C",
                                previewText: "#F5F5F7"
                            },
                            {
                                presetId: "native-kde",
                                title: i18n("Native KDE"),
                                subtitle: i18n("Follows Plasma"),
                                bgSide: Qt.darker(Theme.systemWindow, 1.08),
                                bgCanvas: Theme.systemWindow,
                                bgCard: Theme.systemBase,
                                dotColor: Theme.systemHighlight,
                                borderCol: "transparent",
                                previewText: Theme.systemText
                            }
                        ]

                        delegate: Rectangle {
                            id: presetCard
                            required property var modelData
                            readonly property string pid: String(modelData.presetId)
                            readonly property bool selected: root.currentThemePreset === pid

                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            implicitHeight: presetCol.implicitHeight + Theme.px(18)
                            radius: Theme.radiusNav
                            color: presetCard.selected
                                   ? Theme.accentSubtle
                                   : (presetMouse.containsMouse ? Theme.bgCardHover : Theme.bgElevated)
                            border.width: presetCard.selected ? 1.5 : 0
                            border.color: Theme.accent

                            Behavior on color { ColorAnimation { duration: Theme.durFast } }

                            ColumnLayout {
                                id: presetCol
                                anchors.fill: parent
                                anchors.margins: Theme.px(9)
                                spacing: Theme.px(7)

                                // Miniature UI preview
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Theme.px(52)
                                    radius: Theme.radiusControl
                                    color: presetCard.modelData.bgCanvas
                                    border.width: presetCard.pid === "oled-black" ? 1 : 0
                                    border.color: presetCard.modelData.borderCol
                                    clip: true

                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: 0

                                        Kirigami.ShadowedRectangle {
                                            Layout.preferredWidth: Theme.px(18)
                                            Layout.fillHeight: true
                                            color: presetCard.modelData.bgSide
                                            corners.topLeftRadius: Theme.radiusControl
                                            corners.bottomLeftRadius: Theme.radiusControl
                                            shadow.size: 0

                                            Column {
                                                anchors.centerIn: parent
                                                spacing: 3
                                                Rectangle { width: 8; height: 2.5; radius: 1.5; color: presetCard.modelData.dotColor }
                                                Rectangle { width: 8; height: 2.5; radius: 1.5; color: Theme.withAlpha(presetCard.modelData.previewText, 0.35) }
                                                Rectangle { width: 8; height: 2.5; radius: 1.5; color: Theme.withAlpha(presetCard.modelData.previewText, 0.25) }
                                            }
                                        }

                                        Item {
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true

                                            Rectangle {
                                                visible: presetCard.pid === "adaptive-glass"
                                                anchors.fill: parent
                                                radius: Theme.radiusControl
                                                gradient: Gradient {
                                                    GradientStop { position: 0.0; color: Theme.withAlpha(Theme.ambientColor, 0.26) }
                                                    GradientStop { position: 1.0; color: "transparent" }
                                                }
                                            }

                                            ColumnLayout {
                                                anchors.fill: parent
                                                anchors.margins: Theme.px(6)
                                                spacing: Theme.px(4)

                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: 4
                                                    Rectangle {
                                                        Layout.preferredWidth: Theme.px(16)
                                                        Layout.preferredHeight: Theme.px(16)
                                                        radius: Theme.px(3)
                                                        color: presetCard.modelData.bgCard
                                                        Rectangle {
                                                            anchors.centerIn: parent
                                                            width: Theme.px(7)
                                                            height: Theme.px(7)
                                                            radius: width / 2
                                                            color: presetCard.modelData.dotColor
                                                        }
                                                    }
                                                    Rectangle {
                                                        Layout.fillWidth: true
                                                        Layout.preferredHeight: Theme.px(16)
                                                        radius: Theme.px(3)
                                                        color: presetCard.modelData.bgCard
                                                    }
                                                }

                                                Rectangle {
                                                    Layout.fillWidth: true
                                                    Layout.preferredHeight: Theme.px(10)
                                                    radius: Theme.px(3)
                                                    color: presetCard.modelData.bgCard
                                                    Rectangle {
                                                        anchors.left: parent.left
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        anchors.leftMargin: 3
                                                        width: parent.width * 0.45
                                                        height: 2.5
                                                        radius: 1.5
                                                        color: presetCard.modelData.dotColor
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 4

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 1

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: presetCard.modelData.title
                                            color: Theme.textPrimary
                                            font.pixelSize: Theme.fontSm
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: presetCard.modelData.subtitle
                                            color: Theme.textSecondary
                                            font.pixelSize: Theme.fontXs
                                            elide: Text.ElideRight
                                        }
                                    }

                                    Rectangle {
                                        visible: presetCard.selected
                                        Layout.alignment: Qt.AlignVCenter
                                        Layout.preferredWidth: Theme.px(7)
                                        Layout.preferredHeight: Theme.px(7)
                                        radius: width / 2
                                        color: Theme.accent
                                    }
                                }
                            }

                            MouseArea {
                                id: presetMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    ytmSettings.themePreset = presetCard.pid
                                    ytmSettings.save()
                                }
                            }
                        }
                    }
                }
            }

            // Accent Mode & Custom Swatch Row
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: Theme.px(7)
                    text: i18n("Accent Color")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: Theme.px(10)

                    // Segmented Accent Mode Selector
                    Rectangle {
                        Layout.alignment: Qt.AlignLeft
                        implicitWidth: Math.min(parent.width, accentSegRow.implicitWidth + 6)
                        implicitHeight: Theme.px(34)
                        radius: Theme.radiusPill
                        color: Theme.bgElevated

                        RowLayout {
                            id: accentSegRow
                            anchors.centerIn: parent
                            spacing: 3

                            Repeater {
                                model: [
                                    { modeId: "dynamic", label: i18n("Dynamic (Album Art)") },
                                    { modeId: "system", label: i18n("System (KDE Breeze)") },
                                    { modeId: "custom", label: i18n("Custom") }
                                ]

                                delegate: Item {
                                    id: segBtn
                                    required property var modelData
                                    readonly property string mid: String(modelData.modeId)
                                    readonly property bool selected: root.currentAccentMode === mid

                                    implicitWidth: segLbl.implicitWidth + Theme.px(22)
                                    implicitHeight: Theme.px(28)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusPill
                                        color: segBtn.selected
                                               ? Theme.accent
                                               : (segMouse.containsMouse ? Theme.hoverOverlayStrong : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                    }

                                    Controls.Label {
                                        id: segLbl
                                        anchors.centerIn: parent
                                        text: segBtn.modelData.label
                                        color: segBtn.selected
                                               ? Theme.onAccent
                                               : (segMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                                        font.pixelSize: Theme.fontSm
                                        font.weight: segBtn.selected ? Font.DemiBold : Font.Medium
                                    }

                                    MouseArea {
                                        id: segMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            ytmSettings.accentMode = segBtn.mid
                                            ytmSettings.save()
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Swatches + Custom Hex Input
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.px(8)

                        Repeater {
                            model: [
                                { hex: "#FA2D48", name: i18n("Cider Rose") },
                                { hex: "#3DAEE9", name: i18n("Plasma Blue") },
                                { hex: "#9B7BFF", name: i18n("Violet") },
                                { hex: "#2ED47A", name: i18n("Emerald") },
                                { hex: "#F5A623", name: i18n("Amber") },
                                { hex: "#FF6B4A", name: i18n("Coral") },
                                { hex: "#22D3EE", name: i18n("Cyan") },
                                { hex: "#EC4899", name: i18n("Magenta") }
                            ]

                            delegate: Item {
                                id: swatchItem
                                required property var modelData
                                readonly property string swatchHex: String(modelData.hex)
                                readonly property bool selected: root.currentAccentMode === "custom"
                                                                 && ytmSettings.customAccentColor.toUpperCase() === swatchHex

                                implicitWidth: Theme.px(28)
                                implicitHeight: Theme.px(28)

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: Theme.px(26)
                                    height: Theme.px(26)
                                    radius: width / 2
                                    color: "transparent"
                                    border.width: swatchItem.selected ? 2 : 0
                                    border.color: Theme.textPrimary
                                }

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: swatchItem.selected ? Theme.px(18) : Theme.px(20)
                                    height: width
                                    radius: width / 2
                                    color: swatchItem.swatchHex
                                    scale: swatchMouse.containsMouse && !swatchItem.selected ? 1.12 : 1.0
                                    Behavior on scale { NumberAnimation { duration: Theme.durFast; easing.type: Theme.easeStandard } }
                                }

                                MouseArea {
                                    id: swatchMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        ytmSettings.customAccentColor = swatchItem.swatchHex
                                        ytmSettings.accentMode = "custom"
                                        ytmSettings.save()
                                    }
                                }

                                Controls.ToolTip.text: swatchItem.modelData.name
                                Controls.ToolTip.visible: swatchMouse.containsMouse
                                Controls.ToolTip.delay: 300
                            }
                        }

                        Controls.TextField {
                            id: customHexField
                            implicitWidth: Theme.px(96)
                            implicitHeight: Theme.px(28)
                            placeholderText: "#FA2D48"
                            text: ytmSettings.customAccentColor
                            font.family: "monospace"
                            font.pixelSize: Theme.fontSm
                            onTextEdited: {
                                const cleaned = text.trim()
                                if (Theme.isValidHex(cleaned)) {
                                    ytmSettings.customAccentColor = cleaned.toUpperCase()
                                    ytmSettings.accentMode = "custom"
                                    ytmSettings.save()
                                }
                            }
                            Connections {
                                target: ytmSettings
                                function onCustomAccentColorChanged() {
                                    if (!customHexField.activeFocus) {
                                        customHexField.text = ytmSettings.customAccentColor
                                    }
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("UI Scale")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.Slider {
                    id: uiScaleSlider
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    from: 0.85
                    to: 1.50
                    stepSize: 0.05
                    snapMode: Controls.Slider.SnapAlways
                    value: ytmSettings.uiScale
                    onMoved: {
                        const rounded = Math.round(value * 20) / 20
                        ytmSettings.uiScale = rounded
                        ytmSettings.save()
                    }
                }

                Controls.Label {
                    Layout.preferredWidth: Theme.px(52)
                    Layout.alignment: Qt.AlignVCenter
                    horizontalAlignment: Text.AlignRight
                    text: Math.round(ytmSettings.uiScale * 100) + "%"
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Reset")
                    font.pixelSize: Theme.fontBody
                    enabled: Math.abs(ytmSettings.uiScale - 1.15) > 0.001
                    onClicked: {
                        ytmSettings.uiScale = 1.15
                        ytmSettings.save()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Player Bar Icons")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.Slider {
                    id: playerBarScaleSlider
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    from: 0.75
                    to: 1.50
                    stepSize: 0.05
                    snapMode: Controls.Slider.SnapAlways
                    value: ytmSettings.playerBarIconScale
                    onMoved: {
                        const rounded = Math.round(value * 20) / 20
                        ytmSettings.playerBarIconScale = rounded
                        ytmSettings.save()
                    }
                }

                Controls.Label {
                    Layout.preferredWidth: Theme.px(52)
                    Layout.alignment: Qt.AlignVCenter
                    horizontalAlignment: Text.AlignRight
                    text: Math.round(ytmSettings.playerBarIconScale * 100) + "%"
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Reset")
                    font.pixelSize: Theme.fontBody
                    enabled: Math.abs(ytmSettings.playerBarIconScale - 1.0) > 0.001
                    onClicked: {
                        ytmSettings.playerBarIconScale = 1.0
                        ytmSettings.save()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignTop
                    Layout.topMargin: Theme.px(6)
                    text: i18n("Lyrics Style")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: Theme.px(10)

                    Repeater {
                        model: [
                            { styleId: "spotlight", title: i18n("Spotlight"), subtitle: i18n("Ambient depth focus") },
                            { styleId: "karaoke", title: i18n("Center Stage"), subtitle: i18n("Centered focus card") },
                            { styleId: "editorial", title: i18n("Liner Notes"), subtitle: i18n("Timestamped sheet") }
                        ]

                        delegate: Rectangle {
                            id: styleCard
                            required property var modelData
                            readonly property string sid: String(modelData.styleId)
                            readonly property bool selected: root.currentLyricsStyle === sid

                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.minimumWidth: 0
                            implicitHeight: styleCol.implicitHeight + Theme.px(20)
                            radius: Theme.radiusNav
                            color: styleCard.selected
                                   ? Theme.accentSubtle
                                   : (styleMouse.containsMouse ? Theme.bgCardHover : Theme.bgElevated)
                            border.width: styleCard.selected ? 1.5 : 0
                            border.color: Theme.accent

                            Behavior on color { ColorAnimation { duration: Theme.durFast } }

                            ColumnLayout {
                                id: styleCol
                                anchors.fill: parent
                                anchors.margins: Theme.px(10)
                                spacing: Theme.px(8)

                                // Miniature visual preview box
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Theme.px(56)
                                    radius: Theme.radiusControl
                                    color: Theme.bgCanvas
                                    clip: true

                                    // Preview 1: Spotlight (left-aligned + accent bar + depth fade)
                                    Column {
                                        visible: styleCard.sid === "spotlight"
                                        anchors.fill: parent
                                        anchors.margins: Theme.px(8)
                                        spacing: Theme.px(4)

                                        Rectangle { width: parent.width * 0.52; height: Theme.px(5); radius: 2; color: Theme.textMuted; opacity: 0.45 }
                                        Row {
                                            width: parent.width
                                            spacing: Theme.px(5)
                                            Rectangle { width: 3; height: Theme.px(12); radius: 2; color: Theme.accent }
                                            Rectangle {
                                                width: parent.width * 0.72
                                                height: Theme.px(7)
                                                anchors.verticalCenter: parent.verticalCenter
                                                radius: 3
                                                color: Theme.textPrimary
                                            }
                                        }
                                        Rectangle { width: parent.width * 0.60; height: Theme.px(5); radius: 2; color: Theme.textSecondary; opacity: 0.65 }
                                    }

                                    // Preview 2: Center Stage (centered pill card)
                                    Column {
                                        visible: styleCard.sid === "karaoke"
                                        anchors.centerIn: parent
                                        width: parent.width - Theme.px(16)
                                        spacing: Theme.px(4)

                                        Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: parent.width * 0.46; height: Theme.px(5); radius: 2; color: Theme.textMuted; opacity: 0.45 }
                                        Rectangle {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            width: parent.width * 0.82
                                            height: Theme.px(15)
                                            radius: Theme.radiusControl
                                            color: Theme.withAlpha(Theme.accent, 0.22)
                                            border.width: 1
                                            border.color: Theme.accentOutline

                                            Rectangle {
                                                anchors.centerIn: parent
                                                width: parent.width * 0.72
                                                height: Theme.px(6)
                                                radius: 2
                                                color: Theme.textPrimary
                                            }
                                        }
                                        Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: parent.width * 0.56; height: Theme.px(5); radius: 2; color: Theme.textSecondary; opacity: 0.6 }
                                    }

                                    // Preview 3: Liner Notes (timestamps + vertical rule)
                                    Column {
                                        visible: styleCard.sid === "editorial"
                                        anchors.fill: parent
                                        anchors.margins: Theme.px(8)
                                        spacing: Theme.px(5)

                                        Row {
                                            width: parent.width
                                            spacing: Theme.px(5)
                                            Controls.Label { text: "0:42"; color: Theme.textMuted; font.pixelSize: Math.max(8, Theme.px(8)); font.family: "monospace" }
                                            Rectangle { width: 1.5; height: Theme.px(9); color: Theme.borderStrong }
                                            Rectangle { width: parent.width * 0.46; height: Theme.px(5); anchors.verticalCenter: parent.verticalCenter; radius: 2; color: Theme.textSecondary; opacity: 0.65 }
                                        }
                                        Row {
                                            width: parent.width
                                            spacing: Theme.px(5)
                                            Controls.Label { text: "0:46"; color: Theme.accent; font.pixelSize: Math.max(8, Theme.px(8)); font.family: "monospace"; font.weight: Font.Bold }
                                            Rectangle { width: 2.5; height: Theme.px(10); radius: 1; color: Theme.accent }
                                            Rectangle { width: parent.width * 0.58; height: Theme.px(6); anchors.verticalCenter: parent.verticalCenter; radius: 2; color: Theme.textPrimary }
                                        }
                                        Row {
                                            width: parent.width
                                            spacing: Theme.px(5)
                                            Controls.Label { text: "0:51"; color: Theme.textMuted; font.pixelSize: Math.max(8, Theme.px(8)); font.family: "monospace" }
                                            Rectangle { width: 1.5; height: Theme.px(9); color: Theme.borderStrong }
                                            Rectangle { width: parent.width * 0.42; height: Theme.px(5); anchors.verticalCenter: parent.verticalCenter; radius: 2; color: Theme.textSecondary; opacity: 0.7 }
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.px(6)

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 1

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: styleCard.modelData.title
                                            color: Theme.textPrimary
                                            font.pixelSize: Theme.fontBody
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: styleCard.modelData.subtitle
                                            color: Theme.textSecondary
                                            font.pixelSize: Theme.fontXs
                                            elide: Text.ElideRight
                                        }
                                    }

                                    Rectangle {
                                        visible: styleCard.selected
                                        Layout.alignment: Qt.AlignVCenter
                                        Layout.preferredWidth: Theme.px(8)
                                        Layout.preferredHeight: Theme.px(8)
                                        radius: width / 2
                                        color: Theme.accent
                                    }
                                }
                            }

                            MouseArea {
                                id: styleMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    ytmSettings.lyricsStyle = styleCard.sid
                                    ytmSettings.save()
                                }
                            }
                        }
                    }
                }
            }
        }

        // Account Section
        SettingsCard {
            heading: i18n("YouTube Music Account")

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Session")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: authManager.anonymousMode
                          ? i18n("Anonymous Mode (Not saving history)")
                          : (authManager.signedIn
                             ? authManager.activeAccountLabel
                             : i18n("Not signed in (Anonymous browsing)"))
                    color: authManager.anonymousMode ? Theme.anonymousAccent : Theme.textPrimary
                    font.pixelSize: Theme.fontBody
                    font.weight: (authManager.signedIn || authManager.anonymousMode) ? Font.DemiBold : Font.Normal
                    elide: Text.ElideRight
                }
            }

            Flow {
                Layout.fillWidth: true
                Layout.leftMargin: root.labelColWidth + 10
                spacing: 8

                Controls.Button {
                    text: authManager.anonymousMode
                          ? (authManager.hasSavedAccounts
                             ? i18n("Back to %1", authManager.savedAccountLabel)
                             : i18n("Exit Anonymous Mode"))
                          : i18n("Swap to Anonymous")
                    icon.name: authManager.anonymousMode ? "system-switch-user" : "view-private"
                    font.pixelSize: Theme.fontBody
                    onClicked: authManager.toggleAnonymousMode()
                }

                Controls.Button {
                    text: authManager.signedIn ? i18n("Add Account…") : i18n("Sign in…")
                    icon.name: "dialog-password"
                    font.pixelSize: Theme.fontBody
                    onClicked: root.openAuthDialog()
                }

                Controls.Button {
                    visible: authManager.signedIn
                    text: i18n("Refresh Session")
                    icon.name: "view-refresh"
                    font.pixelSize: Theme.fontBody
                    enabled: !authManager.busy
                    onClicked: authManager.refreshActiveSession(true)
                }

                Controls.Button {
                    visible: authManager.signedIn
                    text: i18n("Sign Out")
                    icon.name: "system-log-out"
                    font.pixelSize: Theme.fontBody
                    onClicked: authManager.signOut()
                }
            }

            Repeater {
                model: authManager.accounts
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 10

                    Controls.Label {
                        Layout.preferredWidth: root.labelColWidth
                        Layout.minimumWidth: root.labelColWidth
                        Layout.alignment: Qt.AlignVCenter
                        text: i18n("Saved Account")
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontBody
                    }

                    Controls.RadioButton {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.alignment: Qt.AlignVCenter
                        text: modelData.label + " (authuser=" + modelData.authUser + ")"
                        font.pixelSize: Theme.fontBody
                        checked: modelData.active === true
                        onClicked: authManager.switchAccount(modelData.id)
                    }

                    Controls.ToolButton {
                        id: removeAccountBtn
                        flat: true
                        hoverEnabled: true
                        padding: 0
                        implicitWidth: Theme.px(30)
                        implicitHeight: Theme.px(30)
                        focusPolicy: Qt.NoFocus
                        Layout.alignment: Qt.AlignVCenter
                        Accessible.name: i18n("Remove account")
                        onClicked: authManager.removeAccount(modelData.id)

                        background: Rectangle {
                            radius: Theme.radiusPill
                            color: removeAccountBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }
                        contentItem: Item {
                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Theme.iconMd
                                height: Theme.iconMd
                                source: "edit-delete"
                                color: removeAccountBtn.hovered ? Theme.danger : Theme.textSecondary
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Stream Cookie Fallback")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.ComboBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    font.pixelSize: Theme.fontBody
                    readonly property var browsers: ["", "firefox", "chromium", "brave", "chrome", "vivaldi"]
                    model: [i18n("Use KytMusic signed-in session (Recommended)"), "firefox", "chromium", "brave", "chrome", "vivaldi"]
                    currentIndex: Math.max(0, browsers.indexOf(ytmSettings.browserCookiesSource))
                    onActivated: function(idx) {
                        ytmSettings.browserCookiesSource = browsers[idx]
                        ytmSettings.save()
                    }
                }
            }
        }

        // Audio Section
        SettingsCard {
            heading: i18n("Audio (libmpv + PipeWire)")

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Audio Quality")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.ComboBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    font.pixelSize: Theme.fontBody
                    readonly property var values: ["high", "auto", "aac", "low"]
                    model: [i18n("High (Opus Preferred)"), i18n("Auto"), i18n("AAC (m4a)"), i18n("Low Data")]
                    currentIndex: Math.max(0, values.indexOf(ytmSettings.audioQuality))
                    onActivated: function(idx) {
                        ytmSettings.audioQuality = values[idx]
                        ytmSettings.save()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Volume Normalization")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.CheckBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Normalize track loudness using YouTube metadata")
                    font.pixelSize: Theme.fontBody
                    checked: mpvController.loudnessNormalization
                    onToggled: mpvController.setLoudnessNormalization(checked)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Equalizer")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Configure 10-Band Equalizer (%1)", mpvController.equalizerPreset)
                    icon.name: "view-media-equalizer"
                    font.pixelSize: Theme.fontBody
                    onClicked: root.openEqualizer()
                }

                Item { Layout.fillWidth: true }
            }
        }

        // Behavior Section
        SettingsCard {
            heading: i18n("Desktop & Behavior")

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Default Search Tab")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Rectangle {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: searchFilterSegRow.implicitWidth + 6
                    implicitHeight: Theme.px(32)
                    radius: Theme.radiusPill
                    color: Theme.bgElevated

                    RowLayout {
                        id: searchFilterSegRow
                        anchors.centerIn: parent
                        spacing: 3

                        Repeater {
                            model: [
                                { fid: "all", label: i18n("All Results") },
                                { fid: "songs", label: i18n("Songs Only") }
                            ]
                            delegate: Item {
                                id: sfBtn
                                required property var modelData
                                readonly property bool selected: root.currentDefaultSearchFilter === modelData.fid
                                implicitWidth: sfLbl.implicitWidth + Theme.px(20)
                                implicitHeight: Theme.px(26)

                                Rectangle {
                                    anchors.fill: parent
                                    radius: Theme.radiusPill
                                    color: sfBtn.selected
                                           ? Theme.accent
                                           : (sfMouse.containsMouse ? Theme.hoverOverlayStrong : "transparent")
                                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                }

                                Controls.Label {
                                    id: sfLbl
                                    anchors.centerIn: parent
                                    text: sfBtn.modelData.label
                                    color: sfBtn.selected
                                           ? Theme.onAccent
                                           : (sfMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                                    font.pixelSize: Theme.fontSm
                                    font.weight: sfBtn.selected ? Font.DemiBold : Font.Medium
                                }

                                MouseArea {
                                    id: sfMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        ytmSettings.defaultSearchFilter = sfBtn.modelData.fid
                                        ytmSettings.save()
                                    }
                                }
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }
            }

            Controls.CheckBox {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Always prefer explicit official audio versions")
                font.pixelSize: Theme.fontBody
                checked: ytmSettings.preferExplicitAudio
                onToggled: {
                    ytmSettings.preferExplicitAudio = checked
                    ytmSettings.save()
                }
            }

            Controls.CheckBox {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Keep Shuffle inside current playlist (loop instead of Autoplay Radio)")
                font.pixelSize: Theme.fontBody
                checked: ytmSettings.loopPlaylistInShuffle
                onToggled: {
                    ytmSettings.loopPlaylistInShuffle = checked
                    ytmSettings.save()
                }
            }

            Controls.CheckBox {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Minimize to system tray when closing window")
                font.pixelSize: Theme.fontBody
                checked: ytmSettings.closeToTray
                onToggled: {
                    ytmSettings.closeToTray = checked
                    ytmSettings.save()
                }
            }

            Controls.CheckBox {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Restore queue and playback position on startup")
                font.pixelSize: Theme.fontBody
                checked: ytmSettings.restoreQueueOnStartup
                onToggled: {
                    ytmSettings.restoreQueueOnStartup = checked
                    ytmSettings.save()
                }
            }

            Controls.CheckBox {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Sync played songs with YouTube Music history")
                font.pixelSize: Theme.fontBody
                checked: ytmSettings.syncPlaybackHistory
                onToggled: {
                    ytmSettings.syncPlaybackHistory = checked
                    ytmSettings.save()
                }
            }

            Controls.CheckBox {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Show desktop notification on track change when unfocused")
                font.pixelSize: Theme.fontBody
                checked: ytmSettings.trackChangeNotifications
                onToggled: {
                    ytmSettings.trackChangeNotifications = checked
                    ytmSettings.save()
                }
            }

            Controls.CheckBox {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Fall back to LRCLIB for time-synced lyrics")
                font.pixelSize: Theme.fontBody
                checked: ytmSettings.lrcLibFallback
                onToggled: {
                    ytmSettings.lrcLibFallback = checked
                    ytmSettings.save()
                }
            }

            Controls.CheckBox {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: i18n("Use system window titlebar and borders (restart required)")
                font.pixelSize: Theme.fontBody
                checked: ytmSettings.useSystemWindowFrame
                onToggled: {
                    ytmSettings.useSystemWindowFrame = checked
                    ytmSettings.save()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.CheckBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Enable single-key keyboard shortcuts (Space, arrows, M, L, S, R, N, F, ?)")
                    font.pixelSize: Theme.fontBody
                    checked: ytmSettings.enableKeyboardShortcuts
                    onToggled: {
                        ytmSettings.enableKeyboardShortcuts = checked
                        ytmSettings.save()
                    }
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Shortcuts…")
                    icon.name: "input-keyboard"
                    font.pixelSize: Theme.fontBody
                    onClicked: root.openShortcutsDialog()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.CheckBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Discord / Vesktop Rich Presence (show playing track)")
                    font.pixelSize: Theme.fontBody
                    checked: ytmSettings.discordRichPresence
                    onToggled: {
                        ytmSettings.discordRichPresence = checked
                        ytmSettings.save()
                    }
                }

                Rectangle {
                    visible: ytmSettings.discordRichPresence
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: rpcStatusRow.implicitWidth + Theme.px(14)
                    implicitHeight: Theme.px(22)
                    radius: Theme.radiusPill
                    color: discordRpc.connected ? Theme.accentSubtle : Theme.glassSurface

                    RowLayout {
                        id: rpcStatusRow
                        anchors.centerIn: parent
                        spacing: Theme.px(6)

                        Rectangle {
                            Layout.preferredWidth: Theme.px(7)
                            Layout.preferredHeight: Theme.px(7)
                            radius: width / 2
                            color: discordRpc.connected ? Theme.accent : Theme.textMuted
                        }

                        Controls.Label {
                            text: discordRpc.connected ? i18n("Connected") : i18n("Waiting for client")
                            color: discordRpc.connected ? Theme.textPrimary : Theme.textMuted
                            font.pixelSize: Theme.fontXs
                            font.weight: Font.Medium
                        }
                    }
                }
            }

            RowLayout {
                visible: ytmSettings.discordRichPresence
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Discord Client ID")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.TextField {
                    id: discordClientIdField
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    placeholderText: "463151177836658699"
                    font.pixelSize: Theme.fontBody
                    font.family: "monospace"
                    text: ytmSettings.discordClientId
                    onEditingFinished: {
                        const clean = text.trim()
                        ytmSettings.discordClientId = clean.length > 0 ? clean : "463151177836658699"
                        ytmSettings.save()
                    }
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Reset")
                    font.pixelSize: Theme.fontBody
                    enabled: ytmSettings.discordClientId !== "463151177836658699"
                    onClicked: {
                        ytmSettings.discordClientId = "463151177836658699"
                        ytmSettings.save()
                        discordClientIdField.text = "463151177836658699"
                    }
                }
            }
        }

        // Scrobbling Section
        SettingsCard {
            heading: i18n("Scrobbling (ListenBrainz & Last.fm)")

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.CheckBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Scrobble played tracks to ListenBrainz")
                    font.pixelSize: Theme.fontBody
                    checked: ytmSettings.listenBrainzEnabled
                    onToggled: {
                        ytmSettings.listenBrainzEnabled = checked
                        ytmSettings.save()
                    }
                }

                Rectangle {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: lbBadgeLbl.implicitWidth + Theme.px(14)
                    implicitHeight: Theme.px(22)
                    radius: Theme.radiusPill
                    color: scrobbler.listenBrainzHasToken ? Theme.accentSubtle : Theme.glassSurface

                    Controls.Label {
                        id: lbBadgeLbl
                        anchors.centerIn: parent
                        text: scrobbler.listenBrainzStatus
                        color: scrobbler.listenBrainzHasToken ? Theme.textPrimary : Theme.textMuted
                        font.pixelSize: Theme.fontXs
                        font.weight: Font.Medium
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("User Token")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.TextField {
                    id: lbTokenField
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    echoMode: TextInput.Password
                    placeholderText: scrobbler.listenBrainzHasToken
                                     ? i18n("Token stored in Keychain (paste new token to replace)")
                                     : i18n("Paste ListenBrainz user token…")
                    font.pixelSize: Theme.fontBody
                    font.family: "monospace"
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Save & Verify")
                    font.pixelSize: Theme.fontBody
                    enabled: !scrobbler.busy && lbTokenField.text.trim().length > 0
                    onClicked: {
                        scrobbler.saveListenBrainzToken(lbTokenField.text)
                        lbTokenField.text = ""
                    }
                }

                Controls.Button {
                    visible: scrobbler.listenBrainzHasToken
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Clear")
                    font.pixelSize: Theme.fontBody
                    enabled: !scrobbler.busy
                    onClicked: scrobbler.clearListenBrainzToken()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.hairline
                opacity: 0.7
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.CheckBox {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Scrobble played tracks to Last.fm")
                    font.pixelSize: Theme.fontBody
                    checked: ytmSettings.lastFmEnabled
                    onToggled: {
                        ytmSettings.lastFmEnabled = checked
                        ytmSettings.save()
                    }
                }

                Rectangle {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: lfmBadgeLbl.implicitWidth + Theme.px(14)
                    implicitHeight: Theme.px(22)
                    radius: Theme.radiusPill
                    color: scrobbler.lastFmConfigured ? Theme.accentSubtle : Theme.glassSurface

                    Controls.Label {
                        id: lfmBadgeLbl
                        anchors.centerIn: parent
                        text: scrobbler.lastFmStatus
                        color: scrobbler.lastFmConfigured ? Theme.textPrimary : Theme.textMuted
                        font.pixelSize: Theme.fontXs
                        font.weight: Font.Medium
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Last.fm API Key")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.TextField {
                    id: lfmApiKeyField
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    placeholderText: i18n("32-char Last.fm API key")
                    font.pixelSize: Theme.fontBody
                    font.family: "monospace"
                    text: ytmSettings.lastFmApiKey
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("API Secret")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.TextField {
                    id: lfmApiSecretField
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    echoMode: TextInput.Password
                    placeholderText: scrobbler.lastFmHasSecret
                                     ? i18n("Secret stored in Keychain (leave blank to keep)")
                                     : i18n("Last.fm shared secret")
                    font.pixelSize: Theme.fontBody
                    font.family: "monospace"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Session Key")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.TextField {
                    id: lfmSessionKeyField
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    echoMode: TextInput.Password
                    placeholderText: scrobbler.lastFmHasSession
                                     ? i18n("Session stored in Keychain (optional manual override)")
                                     : i18n("Populated automatically by browser authorization")
                    font.pixelSize: Theme.fontBody
                    font.family: "monospace"
                }
            }

            Flow {
                Layout.fillWidth: true
                Layout.leftMargin: root.labelColWidth + 10
                spacing: 8

                Controls.Button {
                    text: i18n("Authorize in Browser")
                    icon.name: "internet-web-browser"
                    font.pixelSize: Theme.fontBody
                    enabled: !scrobbler.busy
                             && lfmApiKeyField.text.trim().length > 0
                             && (lfmApiSecretField.text.trim().length > 0 || scrobbler.lastFmHasSecret)
                    onClicked: {
                        scrobbler.startLastFmBrowserAuth(lfmApiKeyField.text, lfmApiSecretField.text)
                        lfmApiSecretField.text = ""
                    }
                }

                Controls.Button {
                    visible: scrobbler.lastFmPendingAuth
                    text: i18n("Complete Authorization")
                    icon.name: "dialog-ok-apply"
                    font.pixelSize: Theme.fontBody
                    enabled: !scrobbler.busy
                    onClicked: scrobbler.completeLastFmBrowserAuth()
                }

                Controls.Button {
                    text: i18n("Save Credentials")
                    icon.name: "document-save"
                    font.pixelSize: Theme.fontBody
                    enabled: !scrobbler.busy && lfmApiKeyField.text.trim().length > 0
                    onClicked: {
                        scrobbler.saveLastFmCredentials(lfmApiKeyField.text,
                                                        lfmApiSecretField.text,
                                                        lfmSessionKeyField.text)
                        lfmApiSecretField.text = ""
                        lfmSessionKeyField.text = ""
                    }
                }

                Controls.Button {
                    visible: scrobbler.lastFmConfigured || scrobbler.lastFmHasSecret || scrobbler.lastFmHasSession
                    text: i18n("Disconnect")
                    icon.name: "edit-clear-all"
                    font.pixelSize: Theme.fontBody
                    enabled: !scrobbler.busy
                    onClicked: scrobbler.clearLastFmCredentials()
                }
            }

            Controls.Label {
                visible: scrobbler.lastScrobbleStatus.length > 0
                Layout.fillWidth: true
                text: scrobbler.lastScrobbleStatus
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSm
                wrapMode: Text.WordWrap
            }

            Controls.Label {
                Layout.fillWidth: true
                text: i18n("Tokens & secrets are stored in your system Keychain (KWallet / Windows Credential Store) and are paused automatically in Anonymous Mode.")
                color: Theme.textMuted
                font.pixelSize: Theme.fontXs
                wrapMode: Text.WordWrap
            }
        }

        // Diagnostics & Cache
        SettingsCard {
            heading: i18n("Cache & Stream Diagnostics")

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("yt-dlp Binary")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.TextField {
                    Layout.preferredWidth: Theme.px(180)
                    Layout.minimumWidth: Theme.px(110)
                    Layout.maximumWidth: Theme.px(240)
                    Layout.alignment: Qt.AlignVCenter
                    font.pixelSize: Theme.fontBody
                    text: ytmSettings.ytDlpPath
                    onEditingFinished: {
                        ytmSettings.ytDlpPath = text.trim().length > 0 ? text.trim() : "yt-dlp"
                        ytmSettings.save()
                        appController.checkYtDlp()
                    }
                }

                Controls.Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: appController.ytDlpChecking ? i18n("Checking…") : appController.ytDlpVersion
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontBody
                    elide: Text.ElideRight
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Recheck")
                    font.pixelSize: Theme.fontBody
                    onClicked: appController.checkYtDlp()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Offline Folder")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.TextField {
                    id: downloadsDirField
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    font.pixelSize: Theme.fontBody
                    text: downloadManager.downloadsDirectory
                    onEditingFinished: downloadManager.setDownloadsDirectory(text)
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Apply")
                    font.pixelSize: Theme.fontBody
                    onClicked: downloadManager.setDownloadsDirectory(downloadsDirField.text)
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Reset")
                    font.pixelSize: Theme.fontBody
                    onClicked: downloadManager.resetDownloadsDirectory()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Offline Tracks")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.Label {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    text: i18np("%1 track (%2)", "%1 tracks (%2)",
                                downloadManager.downloadedCount,
                                downloadManager.totalDownloadsSize)
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontBody
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Clear Downloads")
                    icon.name: "edit-clear-all"
                    font.pixelSize: Theme.fontBody
                    enabled: downloadManager.downloadedCount > 0 || downloadManager.activeCount > 0
                    onClicked: downloadManager.clearAllDownloads()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Local Cache")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Artwork cache: %1", appController.artworkCacheSize)
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontBody
                    elide: Text.ElideRight
                }

                Controls.Button {
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Clear Caches")
                    icon.name: "edit-clear-all"
                    font.pixelSize: Theme.fontBody
                    onClicked: appController.clearAllCaches()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label {
                    Layout.preferredWidth: root.labelColWidth
                    Layout.minimumWidth: root.labelColWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: i18n("Active Stream")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontBody
                }

                Controls.Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignVCenter
                    text: playbackController.hasTrack
                          ? i18n("Format: %1 | Audio: %2 (%3 kbps)",
                                 mpvController.formatId || "-",
                                 mpvController.audioCodec || "-",
                                 mpvController.audioBitrateKbps)
                          : i18n("No active stream")
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
