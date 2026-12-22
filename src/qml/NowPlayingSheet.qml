import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Item {
    id: root

    property int activeTab: 0
    property bool sidePanelOpen: true
    property bool couchMode: false
    property bool couchControlsVisible: true
    property bool couchSeekDragging: false
    property bool lyricsSearchOpen: false
    property bool lyricsPickerOpen: false
    readonly property bool dialogOpen: saveQueueDialog.opened

    function formatClockTime(secs) {
        const s = Math.max(0, Math.floor(secs))
        const h = Math.floor(s / 3600)
        const m = Math.floor((s % 3600) / 60)
        const rem = s % 60
        const pad = function(n) { return n < 10 ? "0" + n : "" + n }
        return h > 0 ? (h + ":" + pad(m) + ":" + pad(rem)) : (m + ":" + pad(rem))
    }

    function bumpCouchControls() {
        root.couchControlsVisible = true
        if (root.visible && root.couchMode) {
            couchHideTimer.restart()
        }
    }

    onCouchModeChanged: {
        if (root.couchMode) {
            root.activeTab = 1
            root.sidePanelOpen = true
            root.bumpCouchControls()
            Qt.callLater(function() {
                if (root.visible && playbackController.lyricsSynced && playbackController.activeLyricIndex >= 0) {
                    lyricsList.positionViewAtIndex(playbackController.activeLyricIndex, ListView.Center)
                }
            })
        } else {
            couchHideTimer.stop()
            root.couchControlsVisible = true
        }
    }

    Timer {
        id: couchHideTimer
        interval: 3000
        repeat: false
        onTriggered: {
            if (root.couchMode && !couchTopHover.hovered && !couchBottomHover.hovered && !root.couchSeekDragging) {
                root.couchControlsVisible = false
            }
        }
    }

    function openLyricsSearch() {
        if (playbackController.hasTrack) {
            lyricsTitleField.text = playbackController.currentTrack.title || ""
            lyricsArtistField.text = playbackController.currentTrack.artistDisplay || ""
        } else {
            lyricsTitleField.text = ""
            lyricsArtistField.text = ""
        }
        lyricsSearchOpen = true
        lyricsTitleField.forceActiveFocus()
    }

    function syncActivePanel() {
        if (!root.visible) {
            return
        }
        playbackController.ensureCurrentTrackMetadataLoaded()
        if (!root.sidePanelOpen) {
            return
        }
        if (root.activeTab === 1 && playbackController.lyricsSynced && playbackController.activeLyricIndex >= 0) {
            Qt.callLater(function() {
                if (root.visible && root.sidePanelOpen && root.activeTab === 1 && playbackController.activeLyricIndex >= 0) {
                    lyricsList.positionViewAtIndex(playbackController.activeLyricIndex, ListView.Center)
                }
            })
        } else if (root.activeTab === 2) {
            playbackController.ensureCreditsLoaded()
        } else if (root.activeTab === 3) {
            appController.ensureRelatedLoaded()
        }
    }

    onActiveTabChanged: syncActivePanel()
    onSidePanelOpenChanged: syncActivePanel()
    onVisibleChanged: syncActivePanel()

    Connections {
        target: playbackController
        function onCurrentTrackChanged() {
            root.lyricsSearchOpen = false
            root.lyricsPickerOpen = false
            root.syncActivePanel()
        }
        function onRelatedBrowseIdChanged() {
            if (root.visible && root.sidePanelOpen && root.activeTab === 3) {
                appController.ensureRelatedLoaded()
            }
        }
    }
    readonly property string lyricsStyle: (ytmSettings.lyricsStyle === "karaoke"
                                           || ytmSettings.lyricsStyle === "editorial")
                                          ? ytmSettings.lyricsStyle
                                          : "spotlight"

    function formatLyricTime(ms) {
        if (ms <= 0) {
            return ""
        }
        const totalSec = Math.floor(ms / 1000)
        const m = Math.floor(totalSec / 60)
        const s = totalSec % 60
        return m + ":" + (s < 10 ? "0" + s : "" + s)
    }

    function lyricsStyleLabel(styleId) {
        if (styleId === "karaoke") {
            return i18n("Center Stage")
        }
        if (styleId === "editorial") {
            return i18n("Liner Notes")
        }
        return i18n("Spotlight")
    }

    function cycleLyricsStyle() {
        if (lyricsStyle === "spotlight") {
            ytmSettings.lyricsStyle = "karaoke"
        } else if (lyricsStyle === "karaoke") {
            ytmSettings.lyricsStyle = "editorial"
        } else {
            ytmSettings.lyricsStyle = "spotlight"
        }
        ytmSettings.save()
    }

    signal closeRequested()
    signal toggleCouchMode()
    signal openBrowse(string browseId, string params)
    signal switchVersionRequested(var track)

    readonly property color ambientTint: playbackController.hasTrack
                                         ? Theme.ambientColor
                                         : Theme.bgSurface

    Rectangle {
        anchors.fill: parent
        color: Theme.bgCanvas
    }

    // Rich multi-stop radial ambient backdrop
    Shape {
        id: ambientBackdrop
        anchors.fill: parent
        visible: root.visible && playbackController.hasTrack
        opacity: Theme.ambientStrength

        ShapePath {
            strokeWidth: 0
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: ambientBackdrop.width * 0.28
                centerY: ambientBackdrop.height * 0.44
                focalX: centerX
                focalY: centerY
                centerRadius: Math.max(ambientBackdrop.width, ambientBackdrop.height) * 0.62
                GradientStop { position: 0.0; color: Theme.withAlpha(root.ambientTint, Theme.isDark ? (root.couchMode ? 0.54 : 0.42) : 0.24) }
                GradientStop { position: 0.52; color: Theme.withAlpha(root.ambientTint, Theme.isDark ? (root.couchMode ? 0.22 : 0.16) : 0.08) }
                GradientStop { position: 1.0; color: "transparent" }
            }
            PathMove { x: 0; y: 0 }
            PathLine { x: ambientBackdrop.width; y: 0 }
            PathLine { x: ambientBackdrop.width; y: ambientBackdrop.height }
            PathLine { x: 0; y: ambientBackdrop.height }
            PathLine { x: 0; y: 0 }
        }

        ShapePath {
            strokeWidth: 0
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: ambientBackdrop.width * 0.80
                centerY: ambientBackdrop.height * 0.72
                focalX: centerX
                focalY: centerY
                centerRadius: Math.max(ambientBackdrop.width, ambientBackdrop.height) * 0.55
                GradientStop { position: 0.0; color: Theme.withAlpha(Theme.accent, Theme.isDark ? 0.22 : 0.12) }
                GradientStop { position: 0.58; color: Theme.withAlpha(Theme.accent, Theme.isDark ? 0.06 : 0.03) }
                GradientStop { position: 1.0; color: "transparent" }
            }
            PathMove { x: 0; y: 0 }
            PathLine { x: ambientBackdrop.width; y: 0 }
            PathLine { x: ambientBackdrop.width; y: ambientBackdrop.height }
            PathLine { x: 0; y: ambientBackdrop.height }
            PathLine { x: 0; y: 0 }
        }
    }

    // Absorb stray clicks/wheel/hover events on empty sheet space so they never fall through
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: function(wheel) { wheel.accepted = true }
    }

    // Track cursor motion anywhere in Couch Mode without blocking clicks/scroll
    HoverHandler {
        enabled: root.visible && root.couchMode
        onPointChanged: root.bumpCouchControls()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.couchMode ? Theme.px(32) : Theme.px(24)
        spacing: Theme.px(20)

        // Top bar (auto-hides in Couch Mode on mouse idle)
        RowLayout {
            id: topBarRow
            Layout.fillWidth: true
            spacing: Theme.px(12)
            opacity: (!root.couchMode || root.couchControlsVisible) ? 1.0 : 0.0
            enabled: opacity > 0.05
            Behavior on opacity { NumberAnimation { duration: 240; easing.type: Theme.easeStandard } }

            HoverHandler {
                id: couchTopHover
                enabled: root.couchMode
            }

            Rectangle {
                implicitWidth: backRow.implicitWidth + Theme.px(24)
                implicitHeight: Theme.px(34)
                radius: Theme.radiusPill
                color: backMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface
                Behavior on color { ColorAnimation { duration: Theme.durFast } }

                RowLayout {
                    id: backRow
                    anchors.centerIn: parent
                    spacing: Theme.px(6)
                    Kirigami.Icon {
                        source: "arrow-down"
                        Layout.preferredWidth: Theme.iconSm
                        Layout.preferredHeight: Theme.iconSm
                        color: Theme.textPrimary
                    }
                    Controls.Label {
                        text: i18n("Back")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                    }
                }

                MouseArea {
                    id: backMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (root.couchMode) {
                            root.toggleCouchMode()
                        } else {
                            root.closeRequested()
                        }
                    }
                }
            }

            Controls.Label {
                Layout.fillWidth: true
                text: playbackController.hasTrack
                      ? (playbackController.currentTrack.title + " — " + playbackController.currentTrack.artistDisplay)
                      : i18n("Now Playing")
                color: Theme.textPrimary
                font.pixelSize: Theme.fontSubhead
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            // Stream stats pill
            Rectangle {
                visible: playbackController.hasTrack && mpvController.audioCodec.length > 0
                radius: Theme.radiusPill
                color: Theme.glassSurface
                implicitWidth: statsLabel.implicitWidth + Theme.px(20)
                implicitHeight: Theme.px(28)

                Controls.Label {
                    id: statsLabel
                    anchors.centerIn: parent
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontXs
                    font.weight: Font.Medium
                    text: {
                        let s = mpvController.audioCodec.toUpperCase()
                        if (mpvController.audioBitrateKbps > 0) s += " • " + mpvController.audioBitrateKbps + " kbps"
                        return s
                    }
                }
            }

            // Switch Version pill
            Rectangle {
                visible: playbackController.hasTrack
                implicitWidth: switchVerRow.implicitWidth + Theme.px(22)
                implicitHeight: Theme.px(32)
                radius: Theme.radiusPill
                color: switchVerMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface
                Behavior on color { ColorAnimation { duration: Theme.durFast } }

                RowLayout {
                    id: switchVerRow
                    anchors.centerIn: parent
                    spacing: Theme.px(6)
                    Kirigami.Icon {
                        source: "view-refresh"
                        Layout.preferredWidth: Theme.iconSm
                        Layout.preferredHeight: Theme.iconSm
                        color: Theme.textSecondary
                    }
                    Controls.Label {
                        text: i18n("Switch Version")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                    }
                }

                MouseArea {
                    id: switchVerMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.switchVersionRequested(playbackController.currentTrack)
                }

                Controls.ToolTip.text: i18n("Pick an alternate Audio/Explicit/Video version of this track")
                Controls.ToolTip.visible: switchVerMouse.containsMouse
                Controls.ToolTip.delay: 300
            }

            // Sleep timer pill
            Rectangle {
                implicitWidth: sleepRow.implicitWidth + Theme.px(22)
                implicitHeight: Theme.px(32)
                radius: Theme.radiusPill
                color: queueManager.sleepTimerRemainingSeconds > 0
                       ? Theme.accentSubtle
                       : (sleepMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface)
                Behavior on color { ColorAnimation { duration: Theme.durFast } }

                RowLayout {
                    id: sleepRow
                    anchors.centerIn: parent
                    spacing: Theme.px(6)
                    Kirigami.Icon {
                        source: "chronometer"
                        Layout.preferredWidth: Theme.iconSm
                        Layout.preferredHeight: Theme.iconSm
                        color: queueManager.sleepTimerRemainingSeconds > 0 ? Theme.accent : Theme.textSecondary
                    }
                    Controls.Label {
                        text: queueManager.sleepTimerRemainingSeconds > 0
                              ? Math.ceil(queueManager.sleepTimerRemainingSeconds / 60) + "m"
                              : i18n("Sleep Timer")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                    }
                }

                MouseArea {
                    id: sleepMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: sleepMenu.popup()
                }

                Controls.ToolTip.text: i18n("Sleep Timer")
                Controls.ToolTip.visible: sleepMouse.containsMouse
                Controls.ToolTip.delay: 300

                Controls.Menu {
                    id: sleepMenu
                    Controls.MenuItem { text: i18n("15 minutes"); onTriggered: queueManager.setSleepTimerMinutes(15) }
                    Controls.MenuItem { text: i18n("30 minutes"); onTriggered: queueManager.setSleepTimerMinutes(30) }
                    Controls.MenuItem { text: i18n("60 minutes"); onTriggered: queueManager.setSleepTimerMinutes(60) }
                    Controls.MenuSeparator { visible: queueManager.sleepTimerRemainingSeconds > 0 }
                    Controls.MenuItem {
                        visible: queueManager.sleepTimerRemainingSeconds > 0
                        text: i18n("Cancel Sleep Timer")
                        onTriggered: queueManager.cancelSleepTimer()
                    }
                }
            }

            // Fullscreen / Couch Mode toggle button
            Rectangle {
                implicitWidth: couchBtnRow.implicitWidth + Theme.px(22)
                implicitHeight: Theme.px(32)
                radius: Theme.radiusPill
                color: root.couchMode
                       ? Theme.accentSubtle
                       : (couchBtnMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface)
                Behavior on color { ColorAnimation { duration: Theme.durFast } }

                RowLayout {
                    id: couchBtnRow
                    anchors.centerIn: parent
                    spacing: Theme.px(6)

                    Kirigami.Icon {
                        source: root.couchMode ? "view-restore" : "view-fullscreen"
                        Layout.preferredWidth: Theme.iconSm
                        Layout.preferredHeight: Theme.iconSm
                        color: root.couchMode ? Theme.accent : Theme.textSecondary
                    }

                    Controls.Label {
                        text: root.couchMode ? i18n("Exit Fullscreen") : i18n("Couch Mode")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                    }
                }

                MouseArea {
                    id: couchBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleCouchMode()
                }

                Controls.ToolTip.text: i18n("Toggle Fullscreen / Couch Lyrics Mode (F / F11)")
                Controls.ToolTip.visible: couchBtnMouse.containsMouse
                Controls.ToolTip.delay: 300
            }

            // Top-right Close Now Playing button
            Item {
                implicitWidth: Theme.px(34)
                implicitHeight: Theme.px(34)

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radiusPill
                    color: topCloseMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Theme.iconMd
                    height: Theme.iconMd
                    source: "window-close"
                    color: topCloseMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary
                }

                MouseArea {
                    id: topCloseMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.closeRequested()
                }

                Controls.ToolTip.text: i18n("Close Now Playing (Esc)")
                Controls.ToolTip.visible: topCloseMouse.containsMouse
                Controls.ToolTip.delay: 300
            }
        }

        // Main Split Content (Audio Artwork + Queue/Lyrics/Related Panel)
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.px(28)

            // Left: Large Album Art + Title/Artist
            Item {
                id: leftPane
                clip: true
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: root.sidePanelOpen
                                     ? Math.min(Theme.px(180), Math.max(120, root.width * 0.28))
                                     : 0
                Layout.preferredWidth: root.sidePanelOpen
                                       ? root.width * (root.couchMode ? 0.42 : 0.44)
                                       : root.width

                readonly property int maxArtSize: root.couchMode
                                                  ? Theme.px(480)
                                                  : (root.sidePanelOpen ? Theme.px(400) : Theme.px(440))
                readonly property int artSize: Math.max(
                    Theme.px(120),
                    Math.min(leftPane.width - Theme.px(32),
                             leftPane.height - (root.couchMode ? Theme.px(230) : Theme.px(184)),
                             maxArtSize)
                )

                ColumnLayout {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: root.couchMode ? -Theme.px(32) : 0
                    width: Math.max(100,
                                    Math.min(leftPane.width - Theme.px(24),
                                             root.couchMode ? Theme.px(520) : (root.sidePanelOpen ? Theme.px(440) : Theme.px(520))))
                    spacing: Theme.px(6)

                    Item {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: leftPane.artSize
                        Layout.preferredHeight: leftPane.artSize
                        Layout.minimumWidth: leftPane.artSize
                        Layout.minimumHeight: leftPane.artSize
                        Layout.maximumWidth: leftPane.artSize
                        Layout.maximumHeight: leftPane.artSize

                        // Soft ambient glow behind artwork
                        Rectangle {
                            anchors.fill: artCard
                            anchors.margins: -Theme.px(14)
                            radius: Theme.radiusArtworkLg + Theme.px(12)
                            color: Theme.withAlpha(root.ambientTint, (Theme.isDark ? 0.24 : 0.14) * Theme.ambientStrength)
                            visible: playbackController.hasTrack
                        }

                        Kirigami.ShadowedRectangle {
                            id: artCard
                            anchors.fill: parent
                            radius: Theme.radiusArtworkLg
                            color: Theme.bgSurface
                            shadow.size: Theme.px(48)
                            shadow.yOffset: Theme.px(16)
                            shadow.color: Theme.isDark ? Qt.rgba(0, 0, 0, 0.62) : Qt.rgba(0, 0, 0, 0.22)

                            RoundedImage {
                                anchors.fill: parent
                                radius: Theme.radiusArtworkLg
                                maxDecodeSize: 768
                                source: (root.visible && playbackController.hasTrack)
                                        ? appController.highResArtworkUrlFor(playbackController.currentTrack.thumbnailUrl || "")
                                        : ""
                                fallbackIcon: "media-optical"
                                fallbackIconSize: Theme.px(64)
                            }
                        }
                    }

                    Controls.Label {
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.px(20)
                        horizontalAlignment: Text.AlignHCenter
                        text: playbackController.hasTrack
                              ? (playbackController.currentTrack.title || "")
                              : i18n("Nothing playing")
                        color: Theme.textPrimary
                        font.pixelSize: root.couchMode ? Theme.px(28) : Theme.fontHeading
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }

                    Controls.Label {
                        id: npArtistLbl
                        readonly property bool canOpen: playbackController.hasTrack
                                                        && (playbackController.currentTrack.primaryArtistBrowseId || "").length > 0
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: playbackController.hasTrack
                              ? (playbackController.currentTrack.artistDisplay || "")
                              : ""
                        color: (canOpen && npArtistMouse.containsMouse) ? Theme.textPrimary : Theme.textSecondary
                        font.pixelSize: root.couchMode ? Theme.px(18) : Theme.fontSubhead
                        font.underline: canOpen && npArtistMouse.containsMouse
                        elide: Text.ElideRight

                        MouseArea {
                            id: npArtistMouse
                            anchors.fill: parent
                            enabled: npArtistLbl.canOpen
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: root.openBrowse(playbackController.currentTrack.primaryArtistBrowseId, "")
                        }

                        Controls.ToolTip.text: i18n("Go to artist: %1", playbackController.currentTrack.artistDisplay || "")
                        Controls.ToolTip.visible: npArtistLbl.canOpen && npArtistMouse.containsMouse
                        Controls.ToolTip.delay: 400
                    }

                    Item {
                        id: npAlbumBtn
                        readonly property bool hasAlbum: playbackController.hasTrack
                                                         && (playbackController.currentTrack.albumTitle || "").length > 0
                        readonly property bool canOpen: hasAlbum
                                                        && (playbackController.currentTrack.albumBrowseId || "").length > 0
                        visible: hasAlbum
                        Layout.alignment: Qt.AlignHCenter
                        Layout.maximumWidth: parent.width
                        implicitWidth: Math.min(parent.width, npAlbumLbl.implicitWidth + Theme.px(16))
                        implicitHeight: Theme.px(26)

                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusPill
                            color: (npAlbumBtn.canOpen && npAlbumMouse.containsMouse) ? Theme.hoverOverlay : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }

                        Controls.Label {
                            id: npAlbumLbl
                            anchors.centerIn: parent
                            width: Math.min(implicitWidth, parent.width - Theme.px(16))
                            horizontalAlignment: Text.AlignHCenter
                            text: playbackController.currentTrack.albumTitle || ""
                            color: (npAlbumBtn.canOpen && npAlbumMouse.containsMouse) ? Theme.textPrimary : Theme.textSecondary
                            font.pixelSize: Theme.fontBody
                            elide: Text.ElideRight
                        }

                        MouseArea {
                            id: npAlbumMouse
                            anchors.fill: parent
                            enabled: npAlbumBtn.canOpen
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: root.openBrowse(playbackController.currentTrack.albumBrowseId, "")
                        }

                        Controls.ToolTip.text: i18n("Go to album: %1", playbackController.currentTrack.albumTitle || "")
                        Controls.ToolTip.visible: npAlbumBtn.canOpen && npAlbumMouse.containsMouse
                        Controls.ToolTip.delay: 400
                    }

                    // Reopen pill row when side panel is hidden
                    Row {
                        visible: !root.sidePanelOpen
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: Theme.px(4)
                        spacing: Theme.px(8)

                        Repeater {
                            model: [
                                i18n("Up Next (%1)", appController.queueModel.count),
                                i18n("Lyrics"),
                                i18n("Credits"),
                                i18n("Related")
                            ]

                            delegate: Item {
                                id: reopenTab
                                required property int index
                                required property string modelData
                                implicitWidth: reopenLbl.implicitWidth + Theme.px(24)
                                implicitHeight: Theme.px(32)

                                Rectangle {
                                    anchors.fill: parent
                                    radius: Theme.radiusPill
                                    color: reopenMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface
                                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                }

                                Controls.Label {
                                    id: reopenLbl
                                    anchors.centerIn: parent
                                    text: reopenTab.modelData
                                    color: Theme.textPrimary
                                    font.pixelSize: Theme.fontSm
                                    font.weight: Font.Medium
                                }

                                MouseArea {
                                    id: reopenMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        root.activeTab = reopenTab.index
                                        root.sidePanelOpen = true
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Right: Surface Container with Queue / Lyrics / Related Tabs
            Rectangle {
                id: rightPane
                visible: root.sidePanelOpen
                clip: true
                Layout.fillWidth: true
                Layout.preferredWidth: root.couchMode
                                       ? Math.min(Theme.px(780), root.width * 0.54)
                                       : Math.min(Theme.px(560), root.width * 0.52)
                Layout.minimumWidth: Math.min(Theme.px(260), Math.max(200, root.width * 0.46))
                Layout.maximumWidth: root.couchMode
                                     ? Math.max(Theme.px(360), root.width * 0.62)
                                     : Math.max(Theme.px(280), root.width * 0.62)
                Layout.fillHeight: true
                radius: 16
                color: root.couchMode ? "transparent" : Theme.glassPanel
                border.width: (!root.couchMode && Theme.isOled) ? 1 : 0
                border.color: Theme.hairline

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: rightPane.width < Theme.px(380) ? Theme.px(10) : Theme.px(16)
                    spacing: Theme.px(12)

                    // Segmented Pill Tabs + Panel Close Button (hidden in distraction-free Couch Mode)
                    RowLayout {
                        visible: !root.couchMode
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: Theme.px(6)

                        Rectangle {
                            Layout.fillWidth: false
                            Layout.minimumWidth: 0
                            Layout.maximumWidth: Math.max(120, rightPane.width - Theme.px(64))
                            implicitWidth: Math.min(segTabsRow.implicitWidth + 6, Layout.maximumWidth)
                            implicitHeight: Theme.px(34)
                            radius: Theme.radiusPill
                            color: Theme.glassSurface
                            clip: true

                            RowLayout {
                                id: segTabsRow
                                anchors.centerIn: parent
                                width: Math.min(implicitWidth, parent.width - 4)
                                spacing: 2

                                Repeater {
                                    model: [
                                        i18n("Up Next (%1)", appController.queueModel.count),
                                        i18n("Lyrics"),
                                        i18n("Credits"),
                                        i18n("Related")
                                    ]

                                    delegate: Item {
                                        id: npTab
                                        required property int index
                                        required property string modelData
                                        readonly property bool active: root.activeTab === index

                                        implicitWidth: npTabLbl.implicitWidth + (rightPane.width < Theme.px(420) ? Theme.px(10) : Theme.px(18))
                                        implicitHeight: Theme.px(28)
                                        Layout.minimumWidth: 0

                                        Rectangle {
                                            anchors.fill: parent
                                            radius: Theme.radiusPill
                                            color: npTab.active
                                                   ? Theme.accentSubtle
                                                   : (npTabMouse.containsMouse ? Theme.hoverOverlay : "transparent")
                                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                        }

                                        Controls.Label {
                                            id: npTabLbl
                                            anchors.centerIn: parent
                                            text: npTab.modelData
                                            color: npTab.active ? Theme.textPrimary : Theme.textSecondary
                                            font.pixelSize: Theme.fontSm
                                            font.weight: npTab.active ? Font.DemiBold : Font.Medium
                                        }

                                        MouseArea {
                                            id: npTabMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.activeTab = npTab.index
                                        }
                                    }
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }

                        Item {
                            implicitWidth: Theme.px(28)
                            implicitHeight: Theme.px(28)

                            Rectangle {
                                anchors.fill: parent
                                radius: Theme.radiusPill
                                color: panelCloseMouse.containsMouse ? Theme.glassElevated : "transparent"
                                Behavior on color { ColorAnimation { duration: Theme.durFast } }
                            }

                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Theme.iconSm
                                height: Theme.iconSm
                                source: "window-close"
                                color: panelCloseMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary
                            }

                            MouseArea {
                                id: panelCloseMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.sidePanelOpen = false
                            }

                            Controls.ToolTip.text: i18n("Close panel")
                            Controls.ToolTip.visible: panelCloseMouse.containsMouse
                            Controls.ToolTip.delay: 300
                        }
                    }

                    StackLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        currentIndex: root.activeTab

                        // Tab 0: Queue
                        ColumnLayout {
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Controls.CheckBox {
                                    text: i18n("Autoplay Radio")
                                    checked: ytmSettings.autoplayRadio
                                    onToggled: {
                                        ytmSettings.autoplayRadio = checked
                                        ytmSettings.save()
                                    }
                                }

                                Rectangle {
                                    visible: queueManager.autoplayRadioActive
                                    implicitWidth: radioActiveLbl.implicitWidth + Theme.px(12)
                                    implicitHeight: Theme.px(22)
                                    radius: Theme.radiusPill
                                    color: Theme.accentSubtle

                                    Controls.Label {
                                        id: radioActiveLbl
                                        anchors.centerIn: parent
                                        text: i18n("Radio Active")
                                        color: Theme.accent
                                        font.pixelSize: Theme.fontXs
                                        font.weight: Font.DemiBold
                                    }
                                }

                                Item { Layout.fillWidth: true }

                                Controls.Button {
                                    text: i18n("Save")
                                    icon.name: "document-save"
                                    enabled: authManager.signedIn && appController.queueModel.count > 0
                                    onClicked: saveQueueDialog.open()
                                }

                                Controls.Button {
                                    text: i18n("Clear")
                                    icon.name: "edit-clear-all"
                                    enabled: appController.queueModel.count > 0
                                    onClicked: queueManager.clear()
                                }
                            }

                            ListView {
                                id: queueList
                                property int draggingIndex: -1
                                property int dropTargetIndex: -1
                                interactive: draggingIndex < 0
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                cacheBuffer: 480
                                spacing: 4
                                model: appController.queueModel

                                delegate: Item {
                                    id: qRow
                                    required property int queueIndex
                                    required property string videoId
                                    required property string title
                                    required property string artistDisplay
                                    required property string durationText
                                    required property string imageSource
                                    required property bool isCurrent
                                    required property bool isAutoplayTrack

                                    readonly property bool isRowHovered: qRowHover.hovered && Theme.hoveredTrackDelegate === qRow

                                    width: ListView.view ? ListView.view.width : 300
                                    implicitHeight: Theme.px(56)

                                    HoverHandler {
                                        id: qRowHover
                                        onHoveredChanged: {
                                            if (hovered) {
                                                Theme.hoveredTrackDelegate = qRow
                                            } else if (Theme.hoveredTrackDelegate === qRow) {
                                                Theme.hoveredTrackDelegate = null
                                            }
                                        }
                                    }

                                    onVisibleChanged: {
                                        if (!visible && Theme.hoveredTrackDelegate === qRow) {
                                            Theme.hoveredTrackDelegate = null
                                        }
                                    }

                                    Component.onDestruction: {
                                        if (Theme.hoveredTrackDelegate === qRow) {
                                            Theme.hoveredTrackDelegate = null
                                        }
                                    }

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusCard
                                        opacity: (queueList.draggingIndex === qRow.queueIndex && queueList.draggingIndex >= 0) ? 0.55 : 1.0
                                        color: qRow.isCurrent
                                               ? Theme.accentSubtle
                                               : (qRow.isRowHovered ? Theme.hoverOverlay : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                    }

                                    Rectangle {
                                        visible: queueList.draggingIndex >= 0
                                                 && queueList.dropTargetIndex === qRow.queueIndex
                                                 && queueList.draggingIndex !== queueList.dropTargetIndex
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: queueList.dropTargetIndex < queueList.draggingIndex ? parent.top : undefined
                                        anchors.bottom: queueList.dropTargetIndex > queueList.draggingIndex ? parent.bottom : undefined
                                        height: 2
                                        radius: 1
                                        color: Theme.accent
                                        z: 5
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        z: 0
                                        hoverEnabled: false
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: queueManager.jumpTo(qRow.queueIndex)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: Theme.px(8)
                                        z: 1
                                        spacing: Theme.px(10)

                                        Item {
                                            Layout.preferredWidth: Theme.px(20)
                                            Layout.preferredHeight: Theme.px(32)
                                            Layout.alignment: Qt.AlignVCenter

                                            Kirigami.Icon {
                                                anchors.centerIn: parent
                                                width: Theme.iconSm
                                                height: Theme.iconSm
                                                source: "drag-surface"
                                                color: qGripMouse.containsMouse || qGripMouse.pressed ? Theme.textPrimary : Theme.textMuted
                                            }

                                            MouseArea {
                                                id: qGripMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                preventStealing: true
                                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                                onPressed: {
                                                    queueList.draggingIndex = qRow.queueIndex
                                                    queueList.dropTargetIndex = qRow.queueIndex
                                                }
                                                onPositionChanged: function(mouse) {
                                                    if (!pressed || queueList.draggingIndex < 0) return
                                                    const pt = qGripMouse.mapToItem(queueList.contentItem, mouse.x, mouse.y)
                                                    const clampedY = Math.max(0, Math.min(queueList.contentHeight - 1, pt.y))
                                                    const target = queueList.indexAt(10, clampedY)
                                                    if (target >= 0) {
                                                        queueList.dropTargetIndex = target
                                                    }
                                                }
                                                onReleased: {
                                                    const from = queueList.draggingIndex
                                                    const to = queueList.dropTargetIndex
                                                    queueList.draggingIndex = -1
                                                    queueList.dropTargetIndex = -1
                                                    if (from >= 0 && to >= 0 && from !== to) {
                                                        queueManager.move(from, to)
                                                    }
                                                }
                                                onCanceled: {
                                                    queueList.draggingIndex = -1
                                                    queueList.dropTargetIndex = -1
                                                }
                                            }
                                        }

                                        RoundedImage {
                                            Layout.preferredWidth: Theme.px(38)
                                            Layout.preferredHeight: Theme.px(38)
                                            Layout.minimumWidth: Theme.px(38)
                                            Layout.minimumHeight: Theme.px(38)
                                            Layout.alignment: Qt.AlignVCenter
                                            radius: Theme.radiusControl
                                            maxDecodeSize: 96
                                            source: (root.visible && root.sidePanelOpen && root.activeTab === 0) ? qRow.imageSource : ""
                                            fallbackIcon: "media-optical"
                                            fallbackIconSize: Theme.iconMd
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: Theme.px(6)
                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    text: qRow.title
                                                    color: qRow.isCurrent ? Theme.accent : Theme.textPrimary
                                                    font.pixelSize: Theme.fontBody
                                                    font.weight: qRow.isCurrent ? Font.DemiBold : Font.Medium
                                                    elide: Text.ElideRight
                                                }
                                                Rectangle {
                                                    visible: qRow.isAutoplayTrack
                                                    Layout.alignment: Qt.AlignVCenter
                                                    implicitWidth: rowRadioLbl.implicitWidth + Theme.px(10)
                                                    implicitHeight: Theme.px(16)
                                                    radius: Theme.radiusPill
                                                    color: Theme.accentSubtle

                                                    Controls.Label {
                                                        id: rowRadioLbl
                                                        anchors.centerIn: parent
                                                        text: i18n("Radio")
                                                        color: Theme.accent
                                                        font.pixelSize: Math.max(8, Theme.px(9))
                                                        font.weight: Font.Bold
                                                    }
                                                }
                                            }
                                            Controls.Label {
                                                Layout.fillWidth: true
                                                text: qRow.artistDisplay
                                                color: Theme.textSecondary
                                                font.pixelSize: Theme.fontSm
                                                elide: Text.ElideRight
                                            }
                                        }

                                        Controls.Label {
                                            text: qRow.durationText
                                            visible: text.length > 0
                                            color: Theme.textMuted
                                            font.pixelSize: Theme.fontSm
                                        }

                                        Controls.ToolButton {
                                            id: queueUpBtn
                                            flat: true
                                            hoverEnabled: true
                                            padding: 0
                                            implicitWidth: Theme.px(28)
                                            implicitHeight: Theme.px(28)
                                            focusPolicy: Qt.NoFocus
                                            enabled: qRow.queueIndex > 0
                                            opacity: enabled ? 1.0 : 0.36
                                            Accessible.name: i18n("Move up")
                                            onClicked: queueManager.move(qRow.queueIndex, qRow.queueIndex - 1)

                                            background: Rectangle {
                                                radius: Theme.radiusPill
                                                color: queueUpBtn.hovered && queueUpBtn.enabled ? Theme.hoverOverlayStrong : "transparent"
                                            }
                                            contentItem: Item {
                                                Kirigami.Icon {
                                                    anchors.centerIn: parent
                                                    width: Theme.iconSm
                                                    height: Theme.iconSm
                                                    source: "arrow-up"
                                                    color: queueUpBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                                                }
                                            }
                                        }

                                        Controls.ToolButton {
                                            id: queueDownBtn
                                            flat: true
                                            hoverEnabled: true
                                            padding: 0
                                            implicitWidth: Theme.px(28)
                                            implicitHeight: Theme.px(28)
                                            focusPolicy: Qt.NoFocus
                                            enabled: qRow.queueIndex + 1 < appController.queueModel.count
                                            opacity: enabled ? 1.0 : 0.36
                                            Accessible.name: i18n("Move down")
                                            onClicked: queueManager.move(qRow.queueIndex, qRow.queueIndex + 1)

                                            background: Rectangle {
                                                radius: Theme.radiusPill
                                                color: queueDownBtn.hovered && queueDownBtn.enabled ? Theme.hoverOverlayStrong : "transparent"
                                            }
                                            contentItem: Item {
                                                Kirigami.Icon {
                                                    anchors.centerIn: parent
                                                    width: Theme.iconSm
                                                    height: Theme.iconSm
                                                    source: "arrow-down"
                                                    color: queueDownBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                                                }
                                            }
                                        }

                                        Controls.ToolButton {
                                            id: queueRemoveBtn
                                            flat: true
                                            hoverEnabled: true
                                            padding: 0
                                            implicitWidth: Theme.px(28)
                                            implicitHeight: Theme.px(28)
                                            focusPolicy: Qt.NoFocus
                                            Accessible.name: i18n("Remove from queue")
                                            onClicked: queueManager.removeAt(qRow.queueIndex)

                                            background: Rectangle {
                                                radius: Theme.radiusPill
                                                color: queueRemoveBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                                            }
                                            contentItem: Item {
                                                Kirigami.Icon {
                                                    anchors.centerIn: parent
                                                    width: Theme.iconSm
                                                    height: Theme.iconSm
                                                    source: "list-remove"
                                                    color: queueRemoveBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Tab 1: Synced / Unsynced Lyrics
                        ColumnLayout {
                            spacing: Theme.px(10)

                            // Stylish Lyrics Meta + Quick Style Switcher (wraps cleanly on narrow windows)
                            Flow {
                                visible: !root.couchMode || root.lyricsSearchOpen || root.lyricsPickerOpen
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: Theme.px(6)

                                Rectangle {
                                    visible: playbackController.lyricsSource.length > 0
                                    implicitWidth: sourceBadgeRow.implicitWidth + Theme.px(16)
                                    implicitHeight: Theme.px(26)
                                    radius: Theme.radiusPill
                                    color: Theme.glassSurface

                                    RowLayout {
                                        id: sourceBadgeRow
                                        anchors.centerIn: parent
                                        spacing: Theme.px(6)

                                        Rectangle {
                                            Layout.preferredWidth: Theme.px(7)
                                            Layout.preferredHeight: Theme.px(7)
                                            radius: width / 2
                                            color: playbackController.lyricsSynced ? Theme.accent : Theme.textMuted
                                        }

                                        Controls.Label {
                                            text: (playbackController.lyricsSynced ? i18n("Synced") : i18n("Plain"))
                                                  + " • " + playbackController.lyricsSource
                                            color: Theme.textSecondary
                                            font.pixelSize: Theme.fontXs
                                            font.weight: Font.Medium
                                            elide: Text.ElideRight
                                        }
                                    }
                                }

                                Item {
                                    implicitWidth: styleSwitchRow.implicitWidth + Theme.px(18)
                                    implicitHeight: Theme.px(26)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusPill
                                        color: styleSwitchMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface
                                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                    }

                                    RowLayout {
                                        id: styleSwitchRow
                                        anchors.centerIn: parent
                                        spacing: Theme.px(5)

                                        Kirigami.Icon {
                                            source: "view-media-lyrics"
                                            Layout.preferredWidth: Theme.iconSm
                                            Layout.preferredHeight: Theme.iconSm
                                            color: Theme.accent
                                        }

                                        Controls.Label {
                                            text: root.lyricsStyleLabel(root.lyricsStyle)
                                            color: Theme.textPrimary
                                            font.pixelSize: Theme.fontXs
                                            font.weight: Font.DemiBold
                                        }
                                    }

                                    MouseArea {
                                        id: styleSwitchMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.cycleLyricsStyle()
                                    }

                                    Controls.ToolTip.text: i18n("Switch lyrics style")
                                    Controls.ToolTip.visible: styleSwitchMouse.containsMouse
                                    Controls.ToolTip.delay: 300
                                }

                                Item {
                                    visible: playbackController.hasTrack
                                    implicitWidth: pickerBtnRow.implicitWidth + Theme.px(18)
                                    implicitHeight: Theme.px(26)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusPill
                                        color: root.lyricsPickerOpen
                                               ? Theme.accentSubtle
                                               : (pickerBtnMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface)
                                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                    }

                                    RowLayout {
                                        id: pickerBtnRow
                                        anchors.centerIn: parent
                                        spacing: Theme.px(5)

                                        Kirigami.Icon {
                                            source: "view-list-text"
                                            Layout.preferredWidth: Theme.iconSm
                                            Layout.preferredHeight: Theme.iconSm
                                            color: root.lyricsPickerOpen ? Theme.accent : Theme.textSecondary
                                        }

                                        Controls.Label {
                                            text: playbackController.lyricsCandidates.length > 1
                                                  ? i18n("Switch Lyrics (%1)", playbackController.lyricsCandidates.length)
                                                  : i18n("Switch Lyrics")
                                            color: Theme.textPrimary
                                            font.pixelSize: Theme.fontXs
                                            font.weight: Font.DemiBold
                                        }
                                    }

                                    MouseArea {
                                        id: pickerBtnMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            root.lyricsPickerOpen = !root.lyricsPickerOpen
                                            if (root.lyricsPickerOpen) {
                                                root.lyricsSearchOpen = false
                                                if (playbackController.lyricsCandidates.length <= 1) {
                                                    playbackController.fetchLyricsAlternatives()
                                                }
                                            }
                                        }
                                    }

                                    Controls.ToolTip.text: i18n("Choose between alternative LRCLIB & YouTube Music lyrics")
                                    Controls.ToolTip.visible: pickerBtnMouse.containsMouse
                                    Controls.ToolTip.delay: 300
                                }

                                Item {
                                    implicitWidth: editQueryRow.implicitWidth + Theme.px(18)
                                    implicitHeight: Theme.px(26)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusPill
                                        color: root.lyricsSearchOpen
                                               ? Theme.accentSubtle
                                               : (editQueryMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface)
                                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                    }

                                    RowLayout {
                                        id: editQueryRow
                                        anchors.centerIn: parent
                                        spacing: Theme.px(5)

                                        Kirigami.Icon {
                                            source: "edit-find"
                                            Layout.preferredWidth: Theme.iconSm
                                            Layout.preferredHeight: Theme.iconSm
                                            color: root.lyricsSearchOpen ? Theme.accent : Theme.textSecondary
                                        }

                                        Controls.Label {
                                            text: lyricsList.count > 0 ? i18n("Edit Query") : i18n("Search Lyrics")
                                            color: Theme.textPrimary
                                            font.pixelSize: Theme.fontXs
                                            font.weight: Font.DemiBold
                                        }
                                    }

                                    MouseArea {
                                        id: editQueryMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (root.lyricsSearchOpen) {
                                                root.lyricsSearchOpen = false
                                            } else {
                                                root.lyricsPickerOpen = false
                                                root.openLyricsSearch()
                                            }
                                        }
                                    }

                                    Controls.ToolTip.text: i18n("Manually adjust title/artist to search LRCLIB")
                                    Controls.ToolTip.visible: editQueryMouse.containsMouse
                                    Controls.ToolTip.delay: 300
                                }
                            }

                            // Collapsible inline LRCLIB manual lyrics search bar
                            Rectangle {
                                visible: root.lyricsSearchOpen
                                Layout.fillWidth: true
                                implicitHeight: searchLyricsCol.implicitHeight + Theme.px(16)
                                radius: Theme.radiusCard
                                color: Theme.glassSurface

                                ColumnLayout {
                                    id: searchLyricsCol
                                    anchors.fill: parent
                                    anchors.margins: Theme.px(8)
                                    spacing: Theme.px(6)

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.px(6)

                                        Controls.TextField {
                                            id: lyricsTitleField
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            placeholderText: i18n("Song title")
                                            font.pixelSize: Theme.fontSm
                                            onAccepted: playbackController.searchLyricsManually(lyricsTitleField.text, lyricsArtistField.text)
                                        }

                                        Controls.TextField {
                                            id: lyricsArtistField
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            placeholderText: i18n("Artist")
                                            font.pixelSize: Theme.fontSm
                                            onAccepted: playbackController.searchLyricsManually(lyricsTitleField.text, lyricsArtistField.text)
                                        }

                                        Controls.Button {
                                            text: i18n("Search")
                                            icon.name: "edit-find"
                                            enabled: !playbackController.lyricsSearching
                                                     && lyricsTitleField.text.trim().length > 0
                                            onClicked: playbackController.searchLyricsManually(lyricsTitleField.text, lyricsArtistField.text)
                                        }

                                        Controls.ToolButton {
                                            id: closeLyricsSearchBtn
                                            flat: true
                                            hoverEnabled: true
                                            padding: 0
                                            implicitWidth: Theme.px(28)
                                            implicitHeight: Theme.px(28)
                                            focusPolicy: Qt.NoFocus
                                            Accessible.name: i18n("Close lyrics search")
                                            onClicked: root.lyricsSearchOpen = false
                                            Controls.ToolTip.text: i18n("Close lyrics search")
                                            Controls.ToolTip.visible: hovered

                                            background: Rectangle {
                                                radius: Theme.radiusPill
                                                color: closeLyricsSearchBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                                            }
                                            contentItem: Item {
                                                Kirigami.Icon {
                                                    anchors.centerIn: parent
                                                    width: Theme.iconSm
                                                    height: Theme.iconSm
                                                    source: "dialog-close"
                                                    color: closeLyricsSearchBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                                                }
                                            }
                                        }
                                    }

                                    RowLayout {
                                        visible: playbackController.lyricsSearching || playbackController.lyricsStatusMessage.length > 0
                                        Layout.fillWidth: true
                                        spacing: Theme.px(6)

                                        Controls.BusyIndicator {
                                            visible: playbackController.lyricsSearching
                                            running: root.visible && root.sidePanelOpen && root.activeTab === 1
                                                     && visible && playbackController.lyricsSearching
                                            Layout.preferredWidth: Theme.px(16)
                                            Layout.preferredHeight: Theme.px(16)
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: playbackController.lyricsSearching
                                                  ? i18n("Searching LRCLIB...")
                                                  : playbackController.lyricsStatusMessage
                                            color: Theme.textSecondary
                                            font.pixelSize: Theme.fontXs
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }

                            // Collapsible Switch Lyrics Candidate Picker
                            Rectangle {
                                visible: root.lyricsPickerOpen
                                Layout.fillWidth: true
                                implicitHeight: pickerCol.implicitHeight + Theme.px(16)
                                radius: Theme.radiusCard
                                color: Theme.glassSurface

                                ColumnLayout {
                                    id: pickerCol
                                    anchors.fill: parent
                                    anchors.margins: Theme.px(8)
                                    spacing: Theme.px(6)

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.px(6)

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: i18n("Available Lyrics Versions")
                                            color: Theme.textPrimary
                                            font.pixelSize: Theme.fontSm
                                            font.weight: Font.DemiBold
                                        }

                                        Controls.BusyIndicator {
                                            visible: playbackController.lyricsSearching
                                            running: root.visible && root.sidePanelOpen && root.activeTab === 1
                                                     && root.lyricsPickerOpen && playbackController.lyricsSearching
                                            Layout.preferredWidth: Theme.px(16)
                                            Layout.preferredHeight: Theme.px(16)
                                        }

                                        Controls.ToolButton {
                                            id: refreshLyricsCandBtn
                                            flat: true
                                            hoverEnabled: true
                                            padding: 0
                                            implicitWidth: Theme.px(26)
                                            implicitHeight: Theme.px(26)
                                            focusPolicy: Qt.NoFocus
                                            enabled: !playbackController.lyricsSearching
                                            Accessible.name: i18n("Fetch more alternatives")
                                            Controls.ToolTip.text: i18n("Search LRCLIB for more versions")
                                            Controls.ToolTip.visible: hovered
                                            onClicked: playbackController.fetchLyricsAlternatives()

                                            background: Rectangle {
                                                radius: Theme.radiusPill
                                                color: refreshLyricsCandBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                                            }
                                            contentItem: Item {
                                                Kirigami.Icon {
                                                    anchors.centerIn: parent
                                                    width: Theme.iconSm
                                                    height: Theme.iconSm
                                                    source: "view-refresh"
                                                    color: refreshLyricsCandBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                                                }
                                            }
                                        }

                                        Controls.ToolButton {
                                            id: closeLyricsPickerBtn
                                            flat: true
                                            hoverEnabled: true
                                            padding: 0
                                            implicitWidth: Theme.px(26)
                                            implicitHeight: Theme.px(26)
                                            focusPolicy: Qt.NoFocus
                                            Accessible.name: i18n("Close lyrics picker")
                                            Controls.ToolTip.text: i18n("Close")
                                            Controls.ToolTip.visible: hovered
                                            onClicked: root.lyricsPickerOpen = false

                                            background: Rectangle {
                                                radius: Theme.radiusPill
                                                color: closeLyricsPickerBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                                            }
                                            contentItem: Item {
                                                Kirigami.Icon {
                                                    anchors.centerIn: parent
                                                    width: Theme.iconSm
                                                    height: Theme.iconSm
                                                    source: "dialog-close"
                                                    color: closeLyricsPickerBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                                                }
                                            }
                                        }
                                    }

                                    Controls.Label {
                                        visible: playbackController.lyricsCandidates.length === 0 && !playbackController.lyricsSearching
                                        Layout.fillWidth: true
                                        text: i18n("No alternative lyrics found yet. Try Edit Query to search manually.")
                                        color: Theme.textMuted
                                        font.pixelSize: Theme.fontXs
                                        wrapMode: Text.WordWrap
                                    }

                                    ListView {
                                        id: lyricsCandidatesList
                                        visible: playbackController.lyricsCandidates.length > 0
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: Math.min(Theme.px(220), Math.max(Theme.px(52), contentHeight))
                                        clip: true
                                        spacing: Theme.px(4)
                                        model: playbackController.lyricsCandidates

                                        delegate: Rectangle {
                                            id: candCard
                                            required property int index
                                            required property var modelData
                                            readonly property bool selected: index === playbackController.selectedLyricsIndex

                                            width: ListView.view ? ListView.view.width : 280
                                            implicitHeight: candCol.implicitHeight + Theme.px(12)
                                            radius: Theme.radiusControl
                                            color: candCard.selected
                                                   ? Theme.accentSubtle
                                                   : (candMouse.containsMouse ? Theme.hoverOverlayStrong : Theme.bgSurface)
                                            border.width: candCard.selected ? 1 : 0
                                            border.color: Theme.accentOutline

                                            ColumnLayout {
                                                id: candCol
                                                anchors.fill: parent
                                                anchors.margins: Theme.px(8)
                                                spacing: 2

                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    spacing: Theme.px(6)

                                                    Controls.Label {
                                                        Layout.fillWidth: true
                                                        text: candCard.modelData.trackName || i18n("Lyrics")
                                                        color: candCard.selected ? Theme.accent : Theme.textPrimary
                                                        font.pixelSize: Theme.fontSm
                                                        font.weight: Font.DemiBold
                                                        elide: Text.ElideRight
                                                    }

                                                    Rectangle {
                                                        implicitWidth: candBadgeLbl.implicitWidth + Theme.px(10)
                                                        implicitHeight: Theme.px(16)
                                                        radius: Theme.radiusPill
                                                        color: candCard.modelData.synced
                                                               ? Theme.withAlpha(Theme.accent, 0.22)
                                                               : Theme.glassElevated

                                                        Controls.Label {
                                                            id: candBadgeLbl
                                                            anchors.centerIn: parent
                                                            text: candCard.modelData.synced ? i18n("Synced") : i18n("Plain")
                                                            color: candCard.modelData.synced ? Theme.accent : Theme.textSecondary
                                                            font.pixelSize: Math.max(9, Theme.px(10))
                                                            font.weight: Font.Bold
                                                        }
                                                    }
                                                }

                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    text: {
                                                        const parts = []
                                                        if (candCard.modelData.artistName) parts.push(candCard.modelData.artistName)
                                                        if (candCard.modelData.albumName) parts.push(candCard.modelData.albumName)
                                                        if (candCard.modelData.durationText) parts.push(candCard.modelData.durationText)
                                                        parts.push(i18n("%1 lines", candCard.modelData.lineCount || 0))
                                                        if (candCard.modelData.source) parts.push(candCard.modelData.source)
                                                        return parts.join(" • ")
                                                    }
                                                    color: Theme.textSecondary
                                                    font.pixelSize: Theme.fontXs
                                                    elide: Text.ElideRight
                                                }
                                            }

                                            MouseArea {
                                                id: candMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    playbackController.selectLyricsCandidate(candCard.index)
                                                    root.lyricsPickerOpen = false
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true

                                ListView {
                                    id: lyricsList
                                    readonly property real lyricScale: root.couchMode
                                                                       ? Math.max(0.76, Math.min(1.12, width / Theme.px(640)))
                                                                       : Math.max(0.72, Math.min(1.0, width / Theme.px(440)))
                                    anchors.fill: parent
                                    clip: true
                                    cacheBuffer: 480
                                    topMargin: Theme.px(28)
                                    bottomMargin: root.couchMode ? Theme.px(120) : Theme.px(48)
                                    spacing: root.couchMode
                                             ? Theme.px(14)
                                             : (root.lyricsStyle === "spotlight"
                                                ? Theme.px(10)
                                                : (root.lyricsStyle === "karaoke" ? Theme.px(8) : Theme.px(3)))
                                    model: appController.lyricsModel

                                    NumberAnimation {
                                        id: lyricScrollAnim
                                        target: lyricsList
                                        property: "contentY"
                                        duration: 320
                                        easing.type: Theme.easeStandard
                                    }

                                    Connections {
                                        target: playbackController
                                        function onActiveLyricIndexChanged() {
                                            const idx = playbackController.activeLyricIndex
                                            if (!root.visible || !root.sidePanelOpen || root.activeTab !== 1
                                                || idx < 0 || !playbackController.lyricsSynced
                                                || lyricsList.dragging || lyricsList.flicking) {
                                                return
                                            }
                                            const targetItem = lyricsList.itemAtIndex(idx)
                                            if (targetItem && lyricsList.height > 0 && lyricsList.contentHeight > lyricsList.height) {
                                                const minY = -lyricsList.topMargin
                                                const maxY = Math.max(minY, lyricsList.contentHeight + lyricsList.bottomMargin - lyricsList.height)
                                                const desired = Math.max(minY, Math.min(maxY, targetItem.y - (lyricsList.height - targetItem.height) * 0.42))
                                                lyricScrollAnim.stop()
                                                lyricScrollAnim.to = desired
                                                lyricScrollAnim.start()
                                            } else {
                                                lyricsList.positionViewAtIndex(idx, ListView.Center)
                                            }
                                        }
                                    }

                                    Connections {
                                        target: root
                                        function onLyricsStyleChanged() {
                                            lyricScrollAnim.stop()
                                            if (playbackController.activeLyricIndex >= 0 && playbackController.lyricsSynced) {
                                                Qt.callLater(function() {
                                                    lyricsList.positionViewAtIndex(playbackController.activeLyricIndex, ListView.Center)
                                                })
                                            }
                                        }
                                    }

                                    delegate: Item {
                                        id: lyricRow
                                        required property int index
                                        required property int timeMs
                                        required property string lyricText

                                        readonly property bool isActive: playbackController.lyricsSynced
                                                                         && index === playbackController.activeLyricIndex
                                        readonly property bool hasText: lyricText.trim().length > 0
                                        readonly property bool canSeek: playbackController.lyricsSynced && timeMs > 0 && hasText
                                        readonly property int distFromActive: (playbackController.lyricsSynced && playbackController.activeLyricIndex >= 0)
                                                                              ? Math.abs(index - playbackController.activeLyricIndex)
                                                                              : 0
                                        readonly property bool isPast: playbackController.lyricsSynced
                                                                       && playbackController.activeLyricIndex >= 0
                                                                       && index < playbackController.activeLyricIndex

                                        width: ListView.view ? ListView.view.width : 300
                                        clip: true
                                        implicitHeight: {
                                            if (root.lyricsStyle === "karaoke") {
                                                return lyricRow.hasText
                                                       ? Math.max(lyricContentRow.implicitHeight + (lyricRow.isActive ? Theme.px(24) : Theme.px(14)), Theme.px(34))
                                                       : Theme.px(26)
                                            }
                                            if (root.lyricsStyle === "editorial") {
                                                return lyricRow.hasText
                                                       ? Math.max(lyricContentRow.implicitHeight + Theme.px(14), Theme.px(30))
                                                       : Theme.px(20)
                                            }
                                            return lyricRow.hasText
                                                   ? Math.max(lyricContentRow.implicitHeight + (lyricRow.isActive ? Theme.px(22) : Theme.px(14)), Theme.px(32))
                                                   : Theme.px(24)
                                        }

                                        // Spotlight base hover backdrop
                                        Rectangle {
                                            anchors.fill: parent
                                            radius: Theme.radiusNav
                                            visible: root.lyricsStyle === "spotlight" && !lyricRow.isActive
                                            color: (lyricRow.canSeek && lyricMouse.containsMouse) ? Theme.hoverOverlay : "transparent"
                                        }

                                        // Spotlight active ambient gradient wash
                                        Rectangle {
                                            anchors.fill: parent
                                            radius: Theme.radiusNav
                                            visible: root.lyricsStyle === "spotlight" && lyricRow.isActive
                                            gradient: Gradient {
                                                orientation: Gradient.Horizontal
                                                GradientStop { position: 0.0; color: Theme.withAlpha(root.ambientTint, Theme.isDark ? 0.30 : 0.16) }
                                                GradientStop { position: 0.55; color: Theme.withAlpha(Theme.accent, Theme.isDark ? 0.12 : 0.08) }
                                                GradientStop { position: 1.0; color: "transparent" }
                                            }
                                        }

                                        // Center Stage (Karaoke) pill focus card
                                        Rectangle {
                                            anchors.fill: parent
                                            radius: Theme.radiusNav
                                            visible: root.lyricsStyle === "karaoke"
                                            color: lyricRow.isActive
                                                   ? Theme.withAlpha(Theme.accent, Theme.isDark ? 0.18 : 0.14)
                                                   : (lyricRow.canSeek && lyricMouse.containsMouse ? Theme.hoverOverlay : "transparent")
                                        }

                                        // Liner Notes (Editorial) row highlight
                                        Rectangle {
                                            anchors.fill: parent
                                            radius: Theme.radiusCard
                                            visible: root.lyricsStyle === "editorial"
                                            color: lyricRow.isActive
                                                   ? Theme.withAlpha(Theme.accent, Theme.isDark ? 0.12 : 0.10)
                                                   : (lyricRow.canSeek && lyricMouse.containsMouse ? Theme.hoverOverlay : "transparent")
                                        }

                                        RowLayout {
                                            id: lyricContentRow
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.verticalCenter: parent.verticalCenter
                                            anchors.leftMargin: Math.max(6, Math.round(Theme.px(12) * lyricsList.lyricScale))
                                            anchors.rightMargin: Math.max(6, Math.round(Theme.px(12) * lyricsList.lyricScale))
                                            spacing: Math.max(6, Math.round(Theme.px(10) * lyricsList.lyricScale))

                                            // Monospace timestamp column for Liner Notes
                                            Controls.Label {
                                                visible: root.lyricsStyle === "editorial" && playbackController.lyricsSynced && lyricRow.hasText
                                                Layout.preferredWidth: Theme.px(42)
                                                Layout.alignment: Qt.AlignVCenter
                                                horizontalAlignment: Text.AlignRight
                                                text: root.formatLyricTime(lyricRow.timeMs)
                                                font.family: "monospace"
                                                font.pixelSize: Theme.fontXs
                                                font.weight: lyricRow.isActive ? Font.Bold : Font.Normal
                                                color: lyricRow.isActive ? Theme.accent : Theme.textMuted
                                            }

                                            // Left accent pill / editorial hairline rule
                                            Rectangle {
                                                visible: (root.lyricsStyle === "spotlight" && lyricRow.isActive)
                                                         || (root.lyricsStyle === "editorial" && lyricRow.hasText)
                                                Layout.preferredWidth: (root.lyricsStyle === "editorial" && !lyricRow.isActive) ? 1.5 : 3
                                                Layout.preferredHeight: lyricRow.isActive ? Math.max(Theme.px(20), lyricLabel.implicitHeight) : Theme.px(16)
                                                Layout.alignment: Qt.AlignVCenter
                                                radius: 2
                                                color: lyricRow.isActive ? Theme.accent : Theme.borderStrong
                                            }

                                            Controls.Label {
                                                id: lyricLabel
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                Layout.alignment: Qt.AlignVCenter
                                                horizontalAlignment: root.lyricsStyle === "karaoke" ? Text.AlignHCenter : Text.AlignLeft
                                                text: lyricRow.hasText ? lyricRow.lyricText : (root.lyricsStyle === "karaoke" ? "• • •" : "♪")
                                                wrapMode: Text.WordWrap
                                                elide: Text.ElideNone
                                                font.weight: lyricRow.isActive
                                                             ? Font.Bold
                                                             : (root.lyricsStyle === "karaoke" ? Font.Medium : Font.Normal)
                                                font.pixelSize: {
                                                    const s = lyricsList.lyricScale
                                                    if (root.couchMode) {
                                                        if (root.lyricsStyle === "editorial") {
                                                            return Math.max(15, Math.round((lyricRow.isActive ? Theme.px(28) : Theme.px(20)) * s))
                                                        }
                                                        return Math.max(16, Math.round((lyricRow.isActive ? Theme.px(34) : Theme.px(22)) * s))
                                                    }
                                                    if (root.lyricsStyle === "spotlight") {
                                                        return Math.max(13, Math.round((lyricRow.isActive ? Theme.px(25) : Theme.px(15)) * s))
                                                    }
                                                    if (root.lyricsStyle === "karaoke") {
                                                        return Math.max(13, Math.round((lyricRow.isActive ? Theme.px(23) : Theme.px(15)) * s))
                                                    }
                                                    return Math.max(13, Math.round((lyricRow.isActive ? Theme.px(18) : Theme.px(15)) * s))
                                                }
                                                color: lyricRow.isActive
                                                       ? Theme.textPrimary
                                                       : (root.lyricsStyle === "editorial" ? Theme.textSecondary : Theme.textPrimary)
                                                opacity: {
                                                    if (!lyricRow.hasText) {
                                                        return 0.35
                                                    }
                                                    if (!playbackController.lyricsSynced) {
                                                        return 0.90
                                                    }
                                                    if (lyricRow.isActive) {
                                                        return 1.0
                                                    }
                                                    if (lyricRow.canSeek && lyricMouse.containsMouse) {
                                                        return 0.95
                                                    }
                                                    if (root.lyricsStyle === "editorial") {
                                                        return lyricRow.isPast ? 0.48 : 0.84
                                                    }
                                                    if (lyricRow.isPast) {
                                                        return lyricRow.distFromActive === 1 ? 0.38 : 0.24
                                                    }
                                                    return lyricRow.distFromActive === 1 ? 0.64 : (lyricRow.distFromActive === 2 ? 0.44 : 0.28)
                                                }
                                                Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                                Behavior on opacity { NumberAnimation { duration: Theme.durNormal } }
                                            }

                                            // Timestamp chip for Spotlight hover/active
                                            Rectangle {
                                                visible: root.lyricsStyle === "spotlight"
                                                         && lyricRow.canSeek
                                                         && (lyricMouse.containsMouse || lyricRow.isActive)
                                                Layout.alignment: Qt.AlignVCenter
                                                radius: Theme.radiusPill
                                                color: lyricRow.isActive ? Theme.accentSubtle : Theme.glassElevated
                                                implicitWidth: spotTimeLbl.implicitWidth + Theme.px(12)
                                                implicitHeight: Theme.px(20)

                                                Controls.Label {
                                                    id: spotTimeLbl
                                                    anchors.centerIn: parent
                                                    text: root.formatLyricTime(lyricRow.timeMs)
                                                    font.family: "monospace"
                                                    font.pixelSize: Theme.px(10)
                                                    color: lyricRow.isActive ? Theme.accent : Theme.textMuted
                                                }
                                            }
                                        }

                                        MouseArea {
                                            id: lyricMouse
                                            anchors.fill: parent
                                            enabled: lyricRow.canSeek
                                            hoverEnabled: lyricRow.canSeek
                                            cursorShape: lyricRow.canSeek ? Qt.PointingHandCursor : Qt.ArrowCursor
                                            onClicked: {
                                                if (lyricRow.canSeek) {
                                                    mpvController.seek(lyricRow.timeMs / 1000.0)
                                                }
                                            }
                                        }
                                    }

                                    Kirigami.PlaceholderMessage {
                                        anchors.centerIn: parent
                                        width: parent.width - 32
                                        visible: lyricsList.count === 0
                                        icon.name: "view-media-lyrics"
                                        text: playbackController.lyricsSearching
                                              ? i18n("Searching for lyrics...")
                                              : (playbackController.lyricsStatusMessage.length > 0
                                                 ? playbackController.lyricsStatusMessage
                                                 : i18n("No lyrics available for this track"))
                                        helpfulAction: Kirigami.Action {
                                            text: i18n("Search Lyrics")
                                            icon.name: "edit-find"
                                            onTriggered: root.openLyricsSearch()
                                        }
                                    }
                                }

                                // Soft top & bottom gradient edge fades
                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    height: Theme.px(24)
                                    z: 2
                                    visible: lyricsList.count > 0 && !lyricsList.atYBeginning
                                    gradient: Gradient {
                                        GradientStop { position: 0.0; color: Theme.withAlpha(Theme.bgSurface, Theme.isGlass ? 0.82 : 0.95) }
                                        GradientStop { position: 1.0; color: "transparent" }
                                    }
                                }

                                Rectangle {
                                    anchors.bottom: parent.bottom
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    height: Theme.px(32)
                                    z: 2
                                    visible: lyricsList.count > 0 && !lyricsList.atYEnd
                                    gradient: Gradient {
                                        GradientStop { position: 0.0; color: "transparent" }
                                        GradientStop { position: 1.0; color: Theme.withAlpha(Theme.bgSurface, Theme.isGlass ? 0.82 : 0.95) }
                                    }
                                }
                            }
                        }

                        // Tab 2: Song Credits
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: Theme.px(12)

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.px(8)

                                Controls.Label {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: playbackController.creditsTitle.length > 0
                                          ? playbackController.creditsTitle
                                          : (playbackController.hasTrack ? (playbackController.currentTrack.title || "") : i18n("Credits"))
                                    color: Theme.textPrimary
                                    font.pixelSize: Theme.fontSubhead
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }

                                Rectangle {
                                    visible: playbackController.creditsSource.length > 0
                                    implicitWidth: credSourceLbl.implicitWidth + Theme.px(14)
                                    implicitHeight: Theme.px(24)
                                    radius: Theme.radiusPill
                                    color: Theme.glassSurface

                                    Controls.Label {
                                        id: credSourceLbl
                                        anchors.centerIn: parent
                                        text: playbackController.creditsSource
                                        color: Theme.textSecondary
                                        font.pixelSize: Theme.fontXs
                                        font.weight: Font.Medium
                                    }
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true

                                ListView {
                                    id: creditsList
                                    anchors.fill: parent
                                    clip: true
                                    cacheBuffer: 480
                                    spacing: Theme.px(8)
                                    topMargin: Theme.px(2)
                                    bottomMargin: Theme.px(12)
                                    model: playbackController.credits

                                    delegate: Item {
                                        id: credRow
                                        required property var modelData

                                        width: ListView.view ? ListView.view.width : 300
                                        implicitHeight: credCol.implicitHeight + Theme.px(20)

                                        Rectangle {
                                            anchors.fill: parent
                                            radius: Theme.radiusNav
                                            color: credMouse.containsMouse ? Theme.hoverOverlayStrong : Theme.glassSurface
                                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                        }

                                        ColumnLayout {
                                            id: credCol
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.verticalCenter: parent.verticalCenter
                                            anchors.leftMargin: Theme.px(14)
                                            anchors.rightMargin: Theme.px(14)
                                            spacing: Theme.px(3)

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: Theme.px(6)

                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    text: String(credRow.modelData.role || "").toUpperCase()
                                                    color: Theme.textMuted
                                                    font.pixelSize: Theme.fontXs
                                                    font.weight: Font.DemiBold
                                                    font.letterSpacing: 0.8
                                                    elide: Text.ElideRight
                                                }

                                                Kirigami.Icon {
                                                    source: "edit-copy"
                                                    Layout.preferredWidth: Theme.iconSm
                                                    Layout.preferredHeight: Theme.iconSm
                                                    color: Theme.textSecondary
                                                    opacity: credMouse.containsMouse ? 0.85 : 0.0
                                                    Behavior on opacity { NumberAnimation { duration: Theme.durFast } }
                                                }
                                            }

                                            Controls.Label {
                                                Layout.fillWidth: true
                                                text: credRow.modelData.value || ""
                                                color: Theme.textPrimary
                                                font.pixelSize: Theme.fontBody
                                                font.weight: Font.Medium
                                                wrapMode: Text.WordWrap
                                            }
                                        }

                                        MouseArea {
                                            id: credMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: appController.copyText(credRow.modelData.value || "",
                                                                              credRow.modelData.role || "")
                                        }

                                        Controls.ToolTip.text: i18n("Click to copy %1", credRow.modelData.role || "")
                                        Controls.ToolTip.visible: credMouse.containsMouse
                                        Controls.ToolTip.delay: 400
                                    }
                                }

                                Controls.BusyIndicator {
                                    anchors.centerIn: parent
                                    visible: playbackController.creditsLoading && playbackController.credits.length === 0
                                    running: root.visible && root.sidePanelOpen && root.activeTab === 2 && visible
                                }

                                Kirigami.PlaceholderMessage {
                                    anchors.centerIn: parent
                                    width: parent.width - 32
                                    visible: !playbackController.creditsLoading && playbackController.credits.length === 0
                                    icon.name: "documentinfo"
                                    text: i18n("No credits available for this track")
                                }
                            }
                        }

                        // Tab 3: Related
                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            cacheBuffer: 480
                            spacing: 18
                            model: appController.relatedModel

                            delegate: ShelfCarousel {
                                width: ListView.view ? ListView.view.width : 320
                                onOpenBrowse: function(bId, p) { root.openBrowse(bId, p) }
                                onItemActivated: function(item) { appController.playShelfItem(item) }
                                onOpenTrackContextMenu: function(item) { appController.playNextFromMap(item) }
                            }

                            Kirigami.PlaceholderMessage {
                                anchors.centerIn: parent
                                width: parent.width - 32
                                visible: parent.count === 0 && !appController.relatedLoading
                                icon.name: "view-media-track"
                                text: i18n("Related music will appear here while playing")
                            }
                        }
                    }
                }
            }
        }
    }

    // Floating Auto-Hiding Couch Mode Bottom Transport & Progress Dock
    Item {
        id: couchControlsDock
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.px(24)
        z: 30
        width: Math.min(Theme.px(680), Math.max(Theme.px(360), parent.width - Theme.px(56)))
        implicitHeight: couchDockCol.implicitHeight + Theme.px(22)
        visible: root.couchMode && opacity > 0.01
        opacity: (root.couchMode && root.couchControlsVisible) ? 1.0 : 0.0
        enabled: opacity > 0.05
        Behavior on opacity { NumberAnimation { duration: 240; easing.type: Theme.easeStandard } }

        HoverHandler {
            id: couchBottomHover
            enabled: root.couchMode
            onPointChanged: root.bumpCouchControls()
        }

        Kirigami.ShadowedRectangle {
            anchors.fill: parent
            radius: 20
            color: Theme.withAlpha(Theme.bgSurface, Theme.isDark ? 0.88 : 0.94)
            border.width: 1
            border.color: Theme.hairline
            shadow.size: Theme.px(32)
            shadow.yOffset: Theme.px(12)
            shadow.color: Theme.shadowColor
        }

        ColumnLayout {
            id: couchDockCol
            anchors.fill: parent
            anchors.leftMargin: Theme.px(20)
            anchors.rightMargin: Theme.px(20)
            anchors.topMargin: Theme.px(10)
            anchors.bottomMargin: Theme.px(12)
            spacing: Theme.px(8)

            // Progress Slider + Timestamps
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.px(10)

                Controls.Label {
                    Layout.preferredWidth: Theme.px(44)
                    horizontalAlignment: Text.AlignRight
                    text: root.formatClockTime(couchSeekSlider.pressed ? couchSeekSlider.value : mpvController.position)
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontXs
                    font.family: "monospace"
                }

                Controls.Slider {
                    id: couchSeekSlider
                    Layout.fillWidth: true
                    implicitHeight: Theme.px(18)
                    padding: 0
                    from: 0
                    to: Math.max(1.0, mpvController.duration)
                    value: pressed ? value : mpvController.position
                    enabled: playbackController.hasTrack && mpvController.duration > 0
                    onPressedChanged: {
                        root.couchSeekDragging = pressed
                        if (pressed) {
                            root.bumpCouchControls()
                        } else {
                            mpvController.seek(value)
                            root.bumpCouchControls()
                        }
                    }

                    background: Rectangle {
                        x: 0
                        y: parent.height / 2 - 2
                        width: parent.width
                        height: 4
                        radius: 2
                        color: Theme.sliderTrack

                        Rectangle {
                            width: couchSeekSlider.visualPosition * parent.width
                            height: parent.height
                            radius: 2
                            color: Theme.accent
                        }
                    }

                    handle: Rectangle {
                        x: Math.max(0, Math.min(couchSeekSlider.width - width, couchSeekSlider.visualPosition * couchSeekSlider.width - width / 2))
                        y: (couchSeekSlider.height - height) / 2
                        width: couchSeekSlider.pressed || couchSeekSlider.hovered ? 12 : 8
                        height: width
                        radius: width / 2
                        color: Theme.accent
                        border.width: 2
                        border.color: Theme.onAccent
                        Behavior on width { NumberAnimation { duration: 100 } }
                    }
                }

                Controls.Label {
                    Layout.preferredWidth: Theme.px(48)
                    horizontalAlignment: Text.AlignLeft
                    text: ytmSettings.showRemainingTime && mpvController.duration > 0
                          ? "-" + root.formatClockTime(Math.max(0, mpvController.duration - (couchSeekSlider.pressed ? couchSeekSlider.value : mpvController.position)))
                          : root.formatClockTime(mpvController.duration)
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontXs
                    font.family: "monospace"

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            ytmSettings.showRemainingTime = !ytmSettings.showRemainingTime
                            ytmSettings.save()
                        }
                    }
                }
            }

            // Transport + Volume + Exit Fullscreen
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.px(6)

                Controls.ToolButton {
                    id: cLikeBtn
                    flat: true
                    hoverEnabled: true
                    padding: 0
                    implicitWidth: Theme.px(34)
                    implicitHeight: Theme.px(34)
                    focusPolicy: Qt.NoFocus
                    enabled: playbackController.hasTrack
                    Controls.ToolTip.text: i18n("Like (L)")
                    Controls.ToolTip.visible: hovered
                    onClicked: playbackController.toggleLikeCurrent()

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: cLikeBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconMd
                            height: Theme.iconMd
                            source: playbackController.currentTrack.likeStatus === "LIKE" ? "rating" : "rating-unrated"
                            color: playbackController.currentTrack.likeStatus === "LIKE" ? Theme.accent : Theme.textSecondary
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Controls.ToolButton {
                    id: cShuffleBtn
                    flat: true
                    hoverEnabled: true
                    padding: 0
                    implicitWidth: Theme.px(34)
                    implicitHeight: Theme.px(34)
                    focusPolicy: Qt.NoFocus
                    Controls.ToolTip.text: i18n("Shuffle (S)")
                    Controls.ToolTip.visible: hovered
                    onClicked: queueManager.toggleShuffle()

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: queueManager.shuffle ? Theme.accentSubtle : (cShuffleBtn.hovered ? Theme.hoverOverlayStrong : "transparent")
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconMd
                            height: Theme.iconMd
                            source: "media-playlist-shuffle"
                            color: queueManager.shuffle ? Theme.accent : Theme.textSecondary
                        }
                    }
                }

                Controls.ToolButton {
                    id: cPrevBtn
                    flat: true
                    hoverEnabled: true
                    padding: 0
                    implicitWidth: Theme.px(36)
                    implicitHeight: Theme.px(36)
                    focusPolicy: Qt.NoFocus
                    enabled: queueManager.hasPrevious
                    Controls.ToolTip.text: i18n("Previous")
                    Controls.ToolTip.visible: hovered
                    onClicked: playbackController.previous()

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: cPrevBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconLg
                            height: Theme.iconLg
                            source: "media-skip-backward"
                            color: cPrevBtn.enabled ? Theme.textPrimary : Theme.textMuted
                        }
                    }
                }

                Item {
                    id: cPlayBtn
                    readonly property int btnSize: Math.max(38, Math.round(Theme.px(44) / 2) * 2)
                    Layout.preferredWidth: btnSize
                    Layout.preferredHeight: btnSize
                    opacity: playbackController.hasTrack ? 1.0 : 0.45

                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: cPlayMouse.pressed ? Theme.accentPressed : (cPlayMouse.containsMouse ? Theme.accentHover : Theme.accent)
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    }

                    Item {
                        anchors.centerIn: parent
                        width: Theme.px(18)
                        height: Theme.px(18)

                        Shape {
                            anchors.fill: parent
                            visible: !mpvController.playing
                            preferredRendererType: Shape.CurveRenderer
                            transform: Scale {
                                origin.x: 0
                                origin.y: 0
                                xScale: parent.width / 24.0
                                yScale: parent.height / 24.0
                            }
                            ShapePath {
                                strokeColor: "transparent"
                                strokeWidth: 0
                                fillColor: Theme.onAccent
                                PathSvg { path: "M 7.5 4.5 L 19.5 12 L 7.5 19.5 Z" }
                            }
                        }

                        Row {
                            anchors.centerIn: parent
                            visible: mpvController.playing
                            spacing: Math.max(3, Math.round(parent.width * 0.22))
                            Rectangle {
                                width: Math.max(2, Math.round(parent.parent.width * 0.22))
                                height: Math.max(8, Math.round(parent.parent.height * 0.72))
                                radius: 1
                                color: Theme.onAccent
                            }
                            Rectangle {
                                width: Math.max(2, Math.round(parent.parent.width * 0.22))
                                height: Math.max(8, Math.round(parent.parent.height * 0.72))
                                radius: 1
                                color: Theme.onAccent
                            }
                        }
                    }

                    MouseArea {
                        id: cPlayMouse
                        anchors.fill: parent
                        enabled: playbackController.hasTrack
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: playbackController.togglePlayPause()
                    }
                }

                Controls.ToolButton {
                    id: cNextBtn
                    flat: true
                    hoverEnabled: true
                    padding: 0
                    implicitWidth: Theme.px(36)
                    implicitHeight: Theme.px(36)
                    focusPolicy: Qt.NoFocus
                    enabled: queueManager.hasNext
                    Controls.ToolTip.text: i18n("Next")
                    Controls.ToolTip.visible: hovered
                    onClicked: playbackController.next()

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: cNextBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconLg
                            height: Theme.iconLg
                            source: "media-skip-forward"
                            color: cNextBtn.enabled ? Theme.textPrimary : Theme.textMuted
                        }
                    }
                }

                Controls.ToolButton {
                    id: cRepeatBtn
                    flat: true
                    hoverEnabled: true
                    padding: 0
                    implicitWidth: Theme.px(34)
                    implicitHeight: Theme.px(34)
                    focusPolicy: Qt.NoFocus
                    Controls.ToolTip.text: i18n("Repeat (R)")
                    Controls.ToolTip.visible: hovered
                    onClicked: queueManager.cycleRepeatMode()

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: queueManager.repeatMode !== QueueManager.Off
                               ? Theme.accentSubtle
                               : (cRepeatBtn.hovered ? Theme.hoverOverlayStrong : "transparent")
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconMd
                            height: Theme.iconMd
                            source: queueManager.repeatMode === QueueManager.One ? "media-playlist-repeat-song" : "media-playlist-repeat"
                            color: queueManager.repeatMode !== QueueManager.Off ? Theme.accent : Theme.textSecondary
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Controls.ToolButton {
                    id: cMuteBtn
                    flat: true
                    hoverEnabled: true
                    padding: 0
                    implicitWidth: Theme.px(32)
                    implicitHeight: Theme.px(32)
                    focusPolicy: Qt.NoFocus
                    Controls.ToolTip.text: mpvController.muted ? i18n("Unmute (M)") : i18n("Mute (M)")
                    Controls.ToolTip.visible: hovered
                    onClicked: mpvController.setMuted(!mpvController.muted)

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: cMuteBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconMd
                            height: Theme.iconMd
                            source: (mpvController.muted || mpvController.volume === 0)
                                    ? "audio-volume-muted"
                                    : (mpvController.volume < 50 ? "audio-volume-medium" : "audio-volume-high")
                            color: Theme.textSecondary
                        }
                    }
                }

                Controls.ToolButton {
                    id: cExitBtn
                    flat: true
                    hoverEnabled: true
                    padding: 0
                    implicitWidth: Theme.px(34)
                    implicitHeight: Theme.px(34)
                    focusPolicy: Qt.NoFocus
                    Controls.ToolTip.text: i18n("Exit Fullscreen (Esc)")
                    Controls.ToolTip.visible: hovered
                    onClicked: root.toggleCouchMode()

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: cExitBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                    }
                    contentItem: Item {
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconMd
                            height: Theme.iconMd
                            source: "view-restore"
                            color: cExitBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                        }
                    }
                }
            }
        }
    }

    Kirigami.Dialog {
        id: saveQueueDialog
        title: i18n("Save Queue as Playlist")
        preferredWidth: 380
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel

        customFooterActions: [
            Kirigami.Action {
                text: i18n("Save")
                icon.name: "dialog-ok-apply"
                enabled: queueTitleField.text.trim().length > 0
                onTriggered: {
                    appController.saveQueueAsPlaylist(queueTitleField.text)
                    queueTitleField.text = ""
                    saveQueueDialog.close()
                }
            }
        ]

        Controls.TextField {
            id: queueTitleField
            Layout.fillWidth: true
            placeholderText: i18n("Playlist title")
        }
    }
}
