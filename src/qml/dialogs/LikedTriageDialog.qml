import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "../components"

Controls.Popup {
    id: root

    width: Math.min(Theme.px(740), parent ? parent.width - 40 : Theme.px(740))
    height: Math.min(Theme.px(650), parent ? parent.height - 40 : Theme.px(650))
    padding: 0
    modal: true
    focus: true
    dim: true
    closePolicy: appController.triageApplying
                 ? Controls.Popup.NoAutoClose
                 : Controls.Popup.CloseOnEscape

    property int filterMode: 0 // 0=All, 1=Songs Only, 2=Videos Only
    property int orderMode: 0 // 0=Newest first, 1=Oldest first, 2=Random
    property bool autoPreview: false
    property bool confirmStage: false
    property bool scrubDragging: false
    property double pendingSeekRatio: -1
    property string pendingSeekVideoId: ""

    property var orderedVideoIds: []
    property int currentIndex: 0
    property var decisions: ({}) // videoId -> "keep" | "remove" | "skip"
    property var undoStack: []   // [{ videoId, prevDecision, prevIndex }]
    property var checkedRemovals: ({}) // videoId -> bool
    property int decisionsVersion: 0

    readonly property var tracksById: {
        const src = appController.triageTracks || []
        const map = {}
        for (let i = 0; i < src.length; ++i) {
            const t = src[i]
            if (t.videoId) {
                map[t.videoId] = t
            }
        }
        return map
    }

    readonly property int songCount: {
        const src = appController.triageTracks || []
        let n = 0
        for (let i = 0; i < src.length; ++i) {
            if (src[i].isVideo !== true) {
                ++n
            }
        }
        return n
    }

    readonly property int videoCount: {
        const src = appController.triageTracks || []
        let n = 0
        for (let i = 0; i < src.length; ++i) {
            if (src[i].isVideo === true) {
                ++n
            }
        }
        return n
    }

    readonly property int totalCount: root.orderedVideoIds.length
    readonly property string currentVideoId: (root.currentIndex >= 0 && root.currentIndex < root.orderedVideoIds.length)
                                             ? root.orderedVideoIds[root.currentIndex]
                                             : ""
    readonly property var currentTrack: root.currentVideoId.length > 0
                                        ? (root.tracksById[root.currentVideoId] || null)
                                        : null
    readonly property bool isCurrentPlayingTrack: root.currentTrack !== null
                                                  && playbackController.hasTrack
                                                  && (playbackController.currentTrack.videoId === root.currentVideoId
                                                      || playbackController.currentTrack.originalVideoId === root.currentVideoId)

    readonly property int keptCount: {
        const _v = root.decisionsVersion
        let n = 0
        for (const k in root.decisions) {
            if (root.decisions[k] === "keep" && root.tracksById[k]) ++n
        }
        return n
    }

    readonly property int stagedRemoveCount: {
        const _v = root.decisionsVersion
        let n = 0
        for (const k in root.decisions) {
            if (root.decisions[k] === "remove" && root.tracksById[k]) ++n
        }
        return n
    }

    readonly property var stagedRemovalTracks: {
        const _v = root.decisionsVersion
        const out = []
        const src = appController.triageTracks || []
        for (let i = 0; i < src.length; ++i) {
            const t = src[i]
            if (t.videoId && root.decisions[t.videoId] === "remove") {
                out.push(t)
            }
        }
        return out
    }

    readonly property int checkedRemoveCount: {
        const _v = root.decisionsVersion
        const list = root.stagedRemovalTracks
        let n = 0
        for (let i = 0; i < list.length; ++i) {
            const id = list[i].videoId
            if (root.checkedRemovals[id] !== false) ++n
        }
        return n
    }

    readonly property int remainingCount: {
        const _v = root.decisionsVersion
        let n = 0
        for (let i = 0; i < root.orderedVideoIds.length; ++i) {
            const d = root.decisions[root.orderedVideoIds[i]]
            if (!d) ++n
        }
        return n
    }

    function formatClock(secs) {
        const s = Math.max(0, Math.floor(secs || 0))
        const m = Math.floor(s / 60)
        const rem = s % 60
        return m + ":" + (rem < 10 ? "0" + rem : "" + rem)
    }

    function rebuildOrder(preserveDecisions) {
        const src = appController.triageTracks || []
        const filtered = []
        for (let i = 0; i < src.length; ++i) {
            const t = src[i]
            if (!t.videoId) continue
            if (root.filterMode === 1 && t.isVideo === true) continue
            if (root.filterMode === 2 && t.isVideo !== true) continue
            filtered.push(t.videoId)
        }
        if (root.orderMode === 1) {
            filtered.reverse()
        } else if (root.orderMode === 2) {
            for (let i = filtered.length - 1; i > 0; --i) {
                const j = Math.floor(Math.random() * (i + 1))
                const tmp = filtered[i]
                filtered[i] = filtered[j]
                filtered[j] = tmp
            }
        }
        root.orderedVideoIds = filtered
        if (!preserveDecisions) {
            root.decisions = ({})
            root.undoStack = []
            root.checkedRemovals = ({})
            root.decisionsVersion++
            root.currentIndex = 0
        } else if (root.currentIndex >= filtered.length) {
            root.currentIndex = Math.max(0, filtered.length - 1)
        }
    }

    function appendNewLoadedTracks() {
        const src = appController.triageTracks || []
        const existing = {}
        for (let i = 0; i < root.orderedVideoIds.length; ++i) {
            existing[root.orderedVideoIds[i]] = true
        }
        const extras = []
        for (let i = 0; i < src.length; ++i) {
            const t = src[i]
            if (!t.videoId || existing[t.videoId]) continue
            if (root.filterMode === 1 && t.isVideo === true) continue
            if (root.filterMode === 2 && t.isVideo !== true) continue
            extras.push(t.videoId)
        }
        if (extras.length > 0) {
            if (root.orderMode === 1) {
                root.orderedVideoIds = extras.reverse().concat(root.orderedVideoIds)
                root.currentIndex += extras.length
            } else {
                root.orderedVideoIds = root.orderedVideoIds.concat(extras)
            }
        }
    }

    function startPreviewCurrent(seekRatio) {
        if (!root.currentTrack) return
        if (root.isCurrentPlayingTrack) {
            if (seekRatio !== undefined && seekRatio >= 0 && mpvController.duration > 0) {
                mpvController.seek(mpvController.duration * seekRatio)
            }
            if (mpvController.paused) {
                playbackController.togglePlayPause()
            }
            return
        }
        root.pendingSeekRatio = (seekRatio !== undefined) ? seekRatio : -1
        root.pendingSeekVideoId = root.currentVideoId
        appController.previewTriageTrack(root.currentTrack)
    }

    function recordDecision(action) {
        if (root.confirmStage || appController.triageApplying || !root.currentTrack) return
        const id = root.currentVideoId
        const nextDecisions = Object.assign({}, root.decisions)
        const prev = nextDecisions[id] || ""
        nextDecisions[id] = action
        root.decisions = nextDecisions

        if (action === "remove") {
            const nextChecked = Object.assign({}, root.checkedRemovals)
            nextChecked[id] = true
            root.checkedRemovals = nextChecked
        }

        const nextUndo = root.undoStack.slice()
        nextUndo.push({ videoId: id, prevDecision: prev, prevIndex: root.currentIndex })
        root.undoStack = nextUndo
        root.decisionsVersion++

        if (root.currentIndex + 1 < root.orderedVideoIds.length) {
            root.currentIndex += 1
            if (root.autoPreview) {
                root.startPreviewCurrent(-1)
            }
        } else if (root.stagedRemoveCount > 0) {
            root.confirmStage = true
        }
    }

    function undoLast() {
        if (appController.triageApplying || root.undoStack.length === 0) return
        const nextUndo = root.undoStack.slice()
        const entry = nextUndo.pop()
        root.undoStack = nextUndo

        const nextDecisions = Object.assign({}, root.decisions)
        if (entry.prevDecision) {
            nextDecisions[entry.videoId] = entry.prevDecision
        } else {
            delete nextDecisions[entry.videoId]
        }
        root.decisions = nextDecisions
        root.decisionsVersion++
        root.confirmStage = false
        root.currentIndex = Math.max(0, Math.min(entry.prevIndex, root.orderedVideoIds.length - 1))
        if (root.autoPreview) {
            root.startPreviewCurrent(-1)
        }
    }

    function submitRemovals() {
        const list = root.stagedRemovalTracks
        const ids = []
        for (let i = 0; i < list.length; ++i) {
            const id = list[i].videoId
            if (root.checkedRemovals[id] !== false) {
                ids.push(id)
            }
        }
        if (ids.length === 0) {
            return
        }
        appController.applyLikedTriageRemovals(ids)
    }

    function openTriage() {
        root.confirmStage = false
        root.videosOnly = false
        root.orderMode = 0
        root.pendingSeekRatio = -1
        root.pendingSeekVideoId = ""
        appController.prepareLikedTriage()
        root.rebuildOrder(false)
        root.open()
        root.forceActiveFocus()
        if (root.autoPreview && root.currentTrack) {
            root.startPreviewCurrent(-1)
        }
    }

    onClosed: {
        appController.cancelTriageLoad()
        root.pendingSeekRatio = -1
        root.pendingSeekVideoId = ""
    }

    Connections {
        target: appController
        function onTriageStateChanged() {
            if (root.opened && !appController.triageApplying) {
                root.appendNewLoadedTracks()
            }
        }
        function onTriageApplyCompleted(removedCount, failedCount) {
            if (!root.opened) return
            root.confirmStage = false
            root.decisions = ({})
            root.undoStack = []
            root.checkedRemovals = ({})
            root.decisionsVersion++
            root.rebuildOrder(false)
            if (failedCount === 0 && removedCount > 0) {
                root.close()
            }
        }
    }

    Connections {
        target: mpvController
        function onDurationChanged() {
            if (root.opened && root.pendingSeekRatio >= 0
                    && root.pendingSeekVideoId.length > 0
                    && playbackController.hasTrack
                    && (playbackController.currentTrack.videoId === root.pendingSeekVideoId
                        || playbackController.currentTrack.originalVideoId === root.pendingSeekVideoId)
                    && mpvController.duration > 0) {
                const ratio = root.pendingSeekRatio
                root.pendingSeekRatio = -1
                root.pendingSeekVideoId = ""
                mpvController.seek(mpvController.duration * ratio)
            }
        }
    }

    // Keyboard shortcuts active while reviewing
    Shortcut { sequence: "K"; context: Qt.WindowShortcut; enabled: root.opened && !root.confirmStage && !appController.triageApplying; onActivated: root.recordDecision("keep") }
    Shortcut { sequence: "Right"; context: Qt.WindowShortcut; enabled: root.opened && !root.confirmStage && !appController.triageApplying; onActivated: root.recordDecision("keep") }
    Shortcut { sequence: "R"; context: Qt.WindowShortcut; enabled: root.opened && !root.confirmStage && !appController.triageApplying; onActivated: root.recordDecision("remove") }
    Shortcut { sequence: "Delete"; context: Qt.WindowShortcut; enabled: root.opened && !root.confirmStage && !appController.triageApplying; onActivated: root.recordDecision("remove") }
    Shortcut { sequence: "Left"; context: Qt.WindowShortcut; enabled: root.opened && !root.confirmStage && !appController.triageApplying; onActivated: root.recordDecision("remove") }
    Shortcut { sequence: "S"; context: Qt.WindowShortcut; enabled: root.opened && !root.confirmStage && !appController.triageApplying; onActivated: root.recordDecision("skip") }
    Shortcut { sequence: "Down"; context: Qt.WindowShortcut; enabled: root.opened && !root.confirmStage && !appController.triageApplying; onActivated: root.recordDecision("skip") }
    Shortcut { sequences: ["Z", "Ctrl+Z"]; context: Qt.WindowShortcut; enabled: root.opened && !appController.triageApplying && root.undoStack.length > 0; onActivated: root.undoLast() }
    Shortcut { sequence: "Space"; context: Qt.WindowShortcut; enabled: root.opened && !root.confirmStage && !appController.triageApplying && root.currentTrack !== null; onActivated: { if (root.isCurrentPlayingTrack) playbackController.togglePlayPause(); else root.startPreviewCurrent(-1) } }

    background: Kirigami.ShadowedRectangle {
        radius: Theme.radiusArtworkLg
        color: Theme.bgElevated
        border.width: 1
        border.color: Theme.border
        shadow.size: Theme.px(32)
        shadow.yOffset: Theme.px(12)
        shadow.color: Theme.shadowColor
    }

    contentItem: ColumnLayout {
        spacing: 0

        // Header
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.px(18)
            Layout.bottomMargin: Theme.px(12)
            spacing: Theme.px(10)

            Kirigami.Icon {
                source: "edit-clear-list"
                Layout.preferredWidth: Theme.iconLg
                Layout.preferredHeight: Theme.iconLg
                color: Theme.accent
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Controls.Label {
                    text: i18n("Clean Up Liked Songs")
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontSubhead
                    font.weight: Font.Bold
                }
                Controls.Label {
                    text: appController.triageLoadingAll
                          ? i18n("Loading older likes… (%1 loaded)", appController.triageLoadedCount)
                          : i18np("%1 track loaded", "%1 tracks loaded", appController.triageLoadedCount)
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontXs
                }
            }

            Controls.Button {
                visible: appController.triageHasMore && !appController.triageLoadingAll && !appController.triageApplying
                text: i18n("Load All Likes")
                icon.name: "view-refresh"
                onClicked: appController.loadAllLikedForTriage()
            }

            RowLayout {
                visible: appController.triageLoadingAll
                spacing: Theme.px(6)
                Controls.BusyIndicator {
                    running: root.opened && appController.triageLoadingAll
                    Layout.preferredWidth: Theme.px(18)
                    Layout.preferredHeight: Theme.px(18)
                }
                Controls.Button {
                    text: i18n("Cancel")
                    onClicked: appController.cancelTriageLoad()
                }
            }

            Controls.ToolButton {
                id: triageCloseBtn
                flat: true
                hoverEnabled: true
                enabled: !appController.triageApplying
                focusPolicy: Qt.NoFocus
                implicitWidth: Theme.px(32)
                implicitHeight: Theme.px(32)
                onClicked: root.close()
                background: Rectangle {
                    radius: Theme.radiusPill
                    color: triageCloseBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                }
                contentItem: Item {
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: Theme.iconMd
                        height: Theme.iconMd
                        source: "window-close"
                        color: Theme.textSecondary
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.hairline }

        // Filter / Order / Live Counters Bar
        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.px(18)
            Layout.rightMargin: Theme.px(18)
            Layout.topMargin: Theme.px(12)
            Layout.bottomMargin: Theme.px(10)
            spacing: Theme.px(8)
            visible: !root.confirmStage

            Controls.Button {
                text: i18n("All (%1)", (appController.triageTracks || []).length)
                checkable: true
                checked: root.filterMode === 0
                onClicked: {
                    if (root.filterMode !== 0) {
                        root.filterMode = 0
                        root.rebuildOrder(true)
                        root.currentIndex = 0
                    }
                }
            }

            Controls.Button {
                text: i18n("Songs Only (%1)", root.songCount)
                checkable: true
                checked: root.filterMode === 1
                onClicked: {
                    if (root.filterMode !== 1) {
                        root.filterMode = 1
                        root.rebuildOrder(true)
                        root.currentIndex = 0
                    }
                }
            }

            Controls.Button {
                text: i18n("Videos Only (%1)", root.videoCount)
                checkable: true
                checked: root.filterMode === 2
                onClicked: {
                    if (root.filterMode !== 2) {
                        root.filterMode = 2
                        root.rebuildOrder(true)
                        root.currentIndex = 0
                    }
                }
            }

            Controls.ComboBox {
                implicitWidth: Theme.px(150)
                model: [i18n("Newest first"), i18n("Oldest first"), i18n("Random")]
                currentIndex: root.orderMode
                onActivated: function(idx) {
                    root.orderMode = idx
                    root.rebuildOrder(true)
                    root.currentIndex = 0
                }
            }

            Controls.Label {
                height: Theme.px(32)
                verticalAlignment: Text.AlignVCenter
                text: i18n("Kept: %1  ·  Remove: %2  ·  Remaining: %3",
                           root.keptCount, root.stagedRemoveCount, root.remainingCount)
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSm
                font.weight: Font.Medium
            }
        }

        // Main Review Stage
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.confirmStage

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Theme.px(64)
                visible: root.totalCount === 0
                icon.name: root.videosOnly ? "video-x-generic" : "emblem-favorite"
                text: root.videosOnly
                      ? i18n("No video items in your loaded likes")
                      : i18n("No liked songs loaded yet")
                explanation: root.videosOnly
                             ? i18n("Switch back to All or click Load All Likes to scan older items.")
                             : i18n("Wait for Liked Songs to load, then try Clean Up again.")
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.px(22)
                anchors.rightMargin: Theme.px(22)
                anchors.bottomMargin: Theme.px(12)
                spacing: Theme.px(14)
                visible: root.currentTrack !== null

                // Progress bar + counter
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.px(10)

                    Rectangle {
                        Layout.fillWidth: true
                        height: Theme.px(5)
                        radius: Theme.radiusPill
                        color: Theme.bgSurface
                        clip: true

                        Rectangle {
                            height: parent.height
                            width: root.totalCount > 0
                                   ? parent.width * ((root.currentIndex + 1) / root.totalCount)
                                   : 0
                            radius: Theme.radiusPill
                            color: Theme.accent
                        }
                    }

                    Controls.Label {
                        text: (root.currentIndex + 1) + " / " + root.totalCount
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.DemiBold
                    }
                }

                // Track Review Card
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusCard
                    color: Theme.bgSurface

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.px(18)
                        spacing: Theme.px(12)

                        Item {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: Theme.px(180)
                            Layout.preferredHeight: Theme.px(180)

                            RoundedImage {
                                anchors.fill: parent
                                radius: Theme.radiusCard
                                maxDecodeSize: 384
                                source: root.currentTrack
                                        ? (root.currentTrack.highResImageSource || root.currentTrack.imageSource || "")
                                        : ""
                                fallbackIcon: "media-optical"
                                fallbackIconSize: Theme.px(48)
                            }
                        }

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: Theme.px(6)
                            visible: root.currentTrack && root.currentTrack.isVideo === true

                            Rectangle {
                                radius: Theme.radiusPill
                                color: Theme.withAlpha(Theme.accent, 0.18)
                                implicitWidth: vidBadgeRow.implicitWidth + Theme.px(16)
                                implicitHeight: Theme.px(24)

                                RowLayout {
                                    id: vidBadgeRow
                                    anchors.centerIn: parent
                                    spacing: 5
                                    Kirigami.Icon {
                                        source: "video-x-generic"
                                        Layout.preferredWidth: Theme.px(13)
                                        Layout.preferredHeight: Theme.px(13)
                                        color: Theme.accent
                                    }
                                    Controls.Label {
                                        text: i18n("Music Video / YouTube Video")
                                        color: Theme.accent
                                        font.pixelSize: Theme.fontXs
                                        font.weight: Font.DemiBold
                                    }
                                }
                            }
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: root.currentTrack ? (root.currentTrack.title || "") : ""
                            color: Theme.textPrimary
                            font.pixelSize: Theme.fontHeading
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: {
                                if (!root.currentTrack) return ""
                                const parts = []
                                if (root.currentTrack.artistDisplay) parts.push(root.currentTrack.artistDisplay)
                                if (root.currentTrack.albumTitle) parts.push(root.currentTrack.albumTitle)
                                if (root.currentTrack.durationText) parts.push(root.currentTrack.durationText)
                                return parts.join(" • ")
                            }
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontBody
                            elide: Text.ElideRight
                        }

                        // Inline Preview Controls
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: Theme.px(4)
                            spacing: Theme.px(8)

                            Controls.ToolButton {
                                id: pvPlayBtn
                                flat: true
                                hoverEnabled: true
                                focusPolicy: Qt.NoFocus
                                implicitWidth: Theme.px(36)
                                implicitHeight: Theme.px(36)
                                onClicked: {
                                    if (root.isCurrentPlayingTrack) {
                                        playbackController.togglePlayPause()
                                    } else {
                                        root.startPreviewCurrent(-1)
                                    }
                                }
                                background: Rectangle {
                                    radius: width / 2
                                    color: pvPlayBtn.hovered ? Theme.accentHover : Theme.accent
                                }
                                contentItem: Item {
                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        width: Theme.iconMd
                                        height: Theme.iconMd
                                        source: (root.isCurrentPlayingTrack && !mpvController.paused)
                                                ? "media-playback-pause"
                                                : "media-playback-start"
                                        color: Theme.onAccent
                                    }
                                }
                            }

                            Controls.Button {
                                text: "0:00"
                                onClicked: root.startPreviewCurrent(0.0)
                            }

                            Controls.Button {
                                text: "30%"
                                onClicked: root.startPreviewCurrent(0.30)
                            }

                            Controls.Label {
                                text: root.isCurrentPlayingTrack ? root.formatClock(mpvController.position) : "0:00"
                                color: Theme.textMuted
                                font.pixelSize: Theme.fontXs
                            }

                            Controls.Slider {
                                id: previewSlider
                                Layout.fillWidth: true
                                from: 0
                                to: (root.isCurrentPlayingTrack && mpvController.duration > 0) ? mpvController.duration : 1
                                value: root.scrubDragging
                                       ? previewSlider.value
                                       : (root.isCurrentPlayingTrack ? mpvController.position : 0)
                                enabled: root.isCurrentPlayingTrack && mpvController.duration > 0
                                onPressedChanged: {
                                    root.scrubDragging = pressed
                                    if (!pressed && root.isCurrentPlayingTrack && mpvController.duration > 0) {
                                        mpvController.seek(previewSlider.value)
                                    }
                                }
                            }

                            Controls.Label {
                                text: root.isCurrentPlayingTrack && mpvController.duration > 0
                                      ? root.formatClock(mpvController.duration)
                                      : (root.currentTrack && root.currentTrack.durationText ? root.currentTrack.durationText : "")
                                color: Theme.textMuted
                                font.pixelSize: Theme.fontXs
                            }

                            Controls.CheckBox {
                                text: i18n("Auto-preview")
                                checked: root.autoPreview
                                onToggled: root.autoPreview = checked
                            }
                        }
                    }
                }

                // Triage Action Buttons
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: Theme.px(12)

                    Controls.Button {
                        text: i18n("Remove (R)")
                        icon.name: "list-remove"
                        onClicked: root.recordDecision("remove")
                    }

                    Controls.Button {
                        text: i18n("Undo (Z)")
                        icon.name: "edit-undo"
                        enabled: root.undoStack.length > 0
                        onClicked: root.undoLast()
                    }

                    Controls.Button {
                        text: i18n("Skip (S)")
                        icon.name: "go-next"
                        onClicked: root.recordDecision("skip")
                    }

                    Controls.Button {
                        text: i18n("Keep (K)")
                        icon.name: "emblem-ok-symbolic"
                        highlighted: true
                        onClicked: root.recordDecision("keep")
                    }
                }
            }
        }

        // Confirmation Checklist Stage
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Theme.px(18)
            spacing: Theme.px(12)
            visible: root.confirmStage

            Controls.Label {
                Layout.fillWidth: true
                text: i18np("Review %1 track to remove from Liked Songs",
                            "Review %1 tracks to remove from Liked Songs",
                            root.stagedRemovalTracks.length)
                color: Theme.textPrimary
                font.pixelSize: Theme.fontSubhead
                font.weight: Font.Bold
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: root.confirmStage ? root.stagedRemovalTracks : []

                delegate: Rectangle {
                    required property var modelData
                    readonly property string vid: modelData.videoId || ""
                    readonly property bool isChecked: root.checkedRemovals[vid] !== false

                    width: ListView.view ? ListView.view.width : 400
                    height: Theme.px(48)
                    radius: Theme.radiusControl
                    color: Theme.bgSurface

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.px(10)
                        anchors.rightMargin: Theme.px(12)
                        spacing: Theme.px(10)

                        Controls.CheckBox {
                            checked: isChecked
                            enabled: !appController.triageApplying
                            onToggled: {
                                const next = Object.assign({}, root.checkedRemovals)
                                next[vid] = checked
                                root.checkedRemovals = next
                                root.decisionsVersion++
                            }
                        }

                        RoundedImage {
                            Layout.preferredWidth: Theme.px(32)
                            Layout.preferredHeight: Theme.px(32)
                            radius: Theme.radiusControl
                            maxDecodeSize: 64
                            source: modelData.imageSource || ""
                            fallbackIcon: "media-optical"
                            fallbackIconSize: 16
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Controls.Label {
                                Layout.fillWidth: true
                                text: modelData.title || ""
                                color: Theme.textPrimary
                                font.pixelSize: Theme.fontSm
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: modelData.artistDisplay || ""
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontXs
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: appController.triageApplying
                spacing: 6

                Controls.Label {
                    text: i18n("Removing %1 / %2…", appController.triageApplyDone, appController.triageApplyTotal)
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSm
                }

                Controls.ProgressBar {
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(1, appController.triageApplyTotal)
                    value: appController.triageApplyDone
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.hairline }

        // Footer
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.px(14)
            Layout.leftMargin: Theme.px(18)
            Layout.rightMargin: Theme.px(18)
            spacing: Theme.px(10)

            Controls.Label {
                Layout.fillWidth: true
                visible: !root.confirmStage
                text: i18n("Keys: K/→ Keep · R/Del/← Remove · S/↓ Skip · Z Undo · Space Play/Pause")
                color: Theme.textMuted
                font.pixelSize: Theme.fontXs
                elide: Text.ElideRight
            }

            Controls.Button {
                visible: root.confirmStage
                enabled: !appController.triageApplying
                text: i18n("Back to Review")
                icon.name: "go-previous"
                onClicked: root.confirmStage = false
            }

            Item {
                visible: root.confirmStage
                Layout.fillWidth: true
            }

            Controls.Button {
                visible: !root.confirmStage
                enabled: root.stagedRemoveCount > 0 && !appController.triageApplying
                text: i18n("Apply Changes (%1)", root.stagedRemoveCount)
                highlighted: root.stagedRemoveCount > 0
                onClicked: root.confirmStage = true
            }

            Controls.Button {
                visible: root.confirmStage
                enabled: root.checkedRemoveCount > 0 && !appController.triageApplying
                text: i18np("Remove %1 from Liked Songs", "Remove %1 from Liked Songs", root.checkedRemoveCount)
                highlighted: true
                onClicked: root.submitRemovals()
            }
        }
    }
}
