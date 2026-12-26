import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"
import "dialogs"

Kirigami.ApplicationWindow {
    id: root

    readonly property bool useSystemWindowFrame: initialUseSystemWindowFrame
    readonly property bool customFrameActive: !root.useSystemWindowFrame
    readonly property bool isMaximizedOrFullScreen: root.visibility === Window.Maximized
                                                    || root.visibility === Window.FullScreen
    readonly property int windowCornerRadius: (root.customFrameActive && !root.isMaximizedOrFullScreen)
                                              ? Theme.windowRadius
                                              : 0

    title: playbackController.hasTrack
           ? (playbackController.currentTrack.title + " — KytMusic")
           : i18n("KytMusic")
    width: miniPlayerMode ? Kirigami.Units.gridUnit * 22 : Kirigami.Units.gridUnit * 76
    height: miniPlayerMode ? Kirigami.Units.gridUnit * 26 : Kirigami.Units.gridUnit * 50
    minimumWidth: miniPlayerMode ? Kirigami.Units.gridUnit * 19 : Kirigami.Units.gridUnit * 48
    minimumHeight: miniPlayerMode ? Kirigami.Units.gridUnit * 23 : Kirigami.Units.gridUnit * 32
    visible: true
    flags: root.useSystemWindowFrame ? Qt.Window : (Qt.Window | Qt.FramelessWindowHint)
    color: root.useSystemWindowFrame ? Theme.bgCanvas : "transparent"

    // Ensure transparent outer frame has no opaque Kirigami background behind rounded corners
    background: Rectangle {
        color: root.useSystemWindowFrame ? Theme.bgCanvas : "transparent"
    }

    Kirigami.Theme.inherit: false
    Kirigami.Theme.backgroundColor: Theme.bgCanvas
    Kirigami.Theme.alternateBackgroundColor: Theme.bgSurface
    Kirigami.Theme.textColor: Theme.textPrimary
    Kirigami.Theme.disabledTextColor: Theme.textMuted
    Kirigami.Theme.highlightColor: Theme.accent
    Kirigami.Theme.highlightedTextColor: Theme.onAccent

    property bool miniPlayerMode: false
    property bool nowPlayingOpen: false
    property bool couchMode: false
    property bool couchTransitioning: false
    property bool navCollapsed: false
    property int currentNavIndex: 0
    property string activeDetailBrowseId: ""
    property real savedSearchScrollY: 0
    property var navBackStack: []
    property var navForwardStack: []
    property var currentNavEntry: ({ type: "section", navIndex: 0 })
    property bool restoringNavHistory: false

    readonly property bool modalDialogOpen: authDialog.opened
                                           || equalizerDialog.opened
                                           || likedTriageDialog.opened
                                           || playlistPickerDialog.opened
                                           || switchVersionDialog.opened
                                           || shortcutsDialog.opened
                                           || nowPlayingSheet.dialogOpen

    readonly property bool singleKeyShortcutsActive: ytmSettings.enableKeyboardShortcuts
                                                     && !root.textInputFocused
                                                     && !root.modalDialogOpen

    readonly property bool textInputFocused: {
        const item = root.activeFocusItem
        if (!item) {
            return false
        }
        if (item instanceof TextInput
                || item instanceof TextEdit
                || (typeof item.cursorPosition === "number" && typeof item.text === "string")) {
            return item["readOnly"] !== true
        }
        return false
    }

    Binding {
        target: Theme
        property: "uiScale"
        value: Math.max(0.85, Math.min(1.50, ytmSettings.uiScale))
    }

    Binding {
        target: Theme
        property: "playerBarIconScale"
        value: Math.max(0.75, Math.min(1.50, ytmSettings.playerBarIconScale))
    }

    Binding {
        target: Theme
        property: "themePreset"
        value: ytmSettings.themePreset
    }

    Binding {
        target: Theme
        property: "accentMode"
        value: ytmSettings.accentMode
    }

    Binding {
        target: Theme
        property: "customAccentColor"
        value: ytmSettings.customAccentColor
    }

    Binding {
        target: Theme
        property: "hasTrackColor"
        value: playbackController.hasTrack && Boolean(playbackController.dominantColor)
    }

    Binding {
        target: Theme
        property: "trackColor"
        value: (playbackController.hasTrack && playbackController.dominantColor)
               ? playbackController.dominantColor
               : Theme.systemHighlight
    }

    function libraryTabForNavIndex(idx) {
        if (idx === 5) {
            return -1
        }
        if (idx >= 2 && idx <= 7) {
            return idx - 2
        }
        if (idx === 10) {
            return 6
        }
        return -1
    }

    readonly property bool canGoBack: root.couchMode || root.nowPlayingOpen || root.navBackStack.length > 0 || pageStack.depth > 1
    readonly property bool canGoForward: !root.couchMode && !root.nowPlayingOpen && root.navForwardStack.length > 0
    readonly property bool showingDetailPage: Boolean(pageStack.currentItem && pageStack.currentItem.objectName === "detailPage")
    readonly property string effectiveDetailBrowseId: {
        if (!root.showingDetailPage) {
            return ""
        }
        if (appController.detailLoading && root.activeDetailBrowseId.length > 0) {
            return root.activeDetailBrowseId
        }
        return appController.detailHeader.browseId || root.activeDetailBrowseId || ""
    }
    readonly property string effectiveDetailPlaylistId: {
        if (!root.showingDetailPage) {
            return ""
        }
        const headerPlId = appController.detailHeader.playlistId || ""
        if (headerPlId.length > 0 && !(appController.detailLoading && root.activeDetailBrowseId.length > 0)) {
            return headerPlId
        }
        const bId = root.effectiveDetailBrowseId
        return bId.startsWith("VL") ? bId.substring(2) : ""
    }

    function isSidebarPlaylistActive(item) {
        if (!root.showingDetailPage || !item) {
            return false
        }
        const itemBrowseId = item.browseId || ""
        const detailBrowseId = root.effectiveDetailBrowseId
        if (itemBrowseId.length > 0 && detailBrowseId.length > 0 && itemBrowseId === detailBrowseId) {
            return true
        }
        let itemPlId = item.playlistId || ""
        if (itemPlId.length === 0 && itemBrowseId.startsWith("VL")) {
            itemPlId = itemBrowseId.substring(2)
        }
        const detailPlId = root.effectiveDetailPlaylistId
        return itemPlId.length > 0 && detailPlId.length > 0 && itemPlId === detailPlId
    }

    readonly property string currentPageTitle: {
        if (root.nowPlayingOpen) {
            return i18n("Now Playing")
        }
        if (pageStack.currentItem && pageStack.currentItem.objectName === "detailPage") {
            return appController.detailHeader.title || i18n("Details")
        }
        switch (root.currentNavIndex) {
        case 0: return i18n("Home")
        case 1: return i18n("Search")
        case 2: return i18n("Liked Songs")
        case 3: return i18n("Playlists")
        case 4: return i18n("Albums")
        case 6: return i18n("History")
        case 7: return i18n("Uploads")
        case 8: return i18n("Settings")
        case 9: return i18n("Discover")
        case 10: return i18n("Downloads")
        case 11: return i18n("Stats")
        default: return i18n("KytMusic")
        }
    }

    readonly property var mergedSidebarPlaylists: {
        const result = []
        const seen = {}
        if (!authManager.anonymousMode) {
            const pinned = appController.pinnedPlaylists || []
            for (let i = 0; i < pinned.length; ++i) {
                const p = pinned[i]
                const bId = p.browseId || ""
                const plId = p.playlistId || ""
                if (bId.length > 0) seen["b:" + bId] = true
                if (plId.length > 0) seen["p:" + plId] = true
                result.push({
                    browseId: bId,
                    playlistId: plId,
                    title: p.title || "",
                    subtitle: p.subtitle || "",
                    thumbnailUrl: p.thumbnailUrl || "",
                    isPinnedEntry: true
                })
            }
        }
        if (authManager.signedIn) {
            const owned = appController.userPlaylists || []
            for (let i = 0; i < owned.length; ++i) {
                const o = owned[i]
                const bId = o.browseId || ""
                const plId = o.rawPlaylistId || o.playlistId || ""
                if ((bId.length > 0 && seen["b:" + bId]) || (plId.length > 0 && seen["p:" + plId])) {
                    continue
                }
                result.push({
                    browseId: bId,
                    playlistId: plId,
                    title: o.title || "",
                    subtitle: o.subtitle || "",
                    thumbnailUrl: o.thumbnailUrl || "",
                    isPinnedEntry: false
                })
            }
        }
        return result
    }

    component SidebarNavItem: Item {
        id: navItem

        property string label: ""
        property string iconName: ""
        property bool active: false
        property bool collapsed: false
        property color iconTint: active ? Theme.accent : (navMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)

        signal triggered()

        implicitHeight: Theme.navItemHeight
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusNav
            color: navItem.active
                   ? Theme.accentSubtle
                   : (navMouse.containsMouse ? Theme.hoverOverlay : "transparent")
            Behavior on color { ColorAnimation { duration: Theme.durFast } }
        }

        // Left active accent indicator pill
        Rectangle {
            width: 3
            height: 16
            radius: 2
            color: Theme.accent
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            visible: navItem.active
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: navItem.collapsed ? 0 : 10
            anchors.rightMargin: navItem.collapsed ? 0 : 10
            spacing: 9

            Item {
                Layout.fillWidth: navItem.collapsed
                Layout.preferredWidth: navItem.collapsed ? -1 : Theme.iconMd
                Layout.preferredHeight: Theme.iconMd

                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Theme.iconMd
                    height: Theme.iconMd
                    source: navItem.iconName
                    color: navItem.iconTint
                }
            }

            Controls.Label {
                visible: !navItem.collapsed
                Layout.fillWidth: true
                text: navItem.label
                color: navItem.active
                       ? Theme.textPrimary
                       : (navMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                font.pixelSize: Theme.fontBody
                font.weight: navItem.active ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
            }
        }

        MouseArea {
            id: navMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: navItem.triggered()
        }

        Controls.ToolTip.text: navItem.label
        Controls.ToolTip.visible: navItem.collapsed && navMouse.containsMouse
        Controls.ToolTip.delay: 400
    }

    component SidebarSectionHeader: Item {
        id: secHdr

        property string title: ""
        property bool collapsible: false
        property bool sectionCollapsed: false

        signal toggled()

        visible: !root.navCollapsed
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        Layout.topMargin: 10
        Layout.bottomMargin: 2
        implicitHeight: Theme.px(24)

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusControl
            color: (secHdr.collapsible && secHdrMouse.containsMouse) ? Theme.hoverOverlay : "transparent"
            Behavior on color { ColorAnimation { duration: Theme.durFast } }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 8
            spacing: 6

            Controls.Label {
                Layout.fillWidth: true
                text: secHdr.title.toUpperCase()
                color: (secHdr.collapsible && secHdrMouse.containsMouse)
                       ? Theme.textSecondary
                       : Theme.withAlpha(Theme.textMuted, 0.78)
                font.pixelSize: Math.max(9, Theme.px(10))
                font.weight: Font.DemiBold
                font.letterSpacing: 0.9
                elide: Text.ElideRight
            }

            Kirigami.Icon {
                visible: secHdr.collapsible
                source: "go-down"
                Layout.preferredWidth: Theme.px(12)
                Layout.preferredHeight: Theme.px(12)
                color: secHdrMouse.containsMouse ? Theme.textPrimary : Theme.withAlpha(Theme.textMuted, 0.8)
                opacity: secHdrMouse.containsMouse ? 1.0 : 0.7
                rotation: secHdr.sectionCollapsed ? -90 : 0
                Behavior on rotation { NumberAnimation { duration: 140; easing.type: Theme.easeStandard } }
            }
        }

        MouseArea {
            id: secHdrMouse
            anchors.fill: parent
            enabled: secHdr.collapsible
            hoverEnabled: secHdr.collapsible
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: secHdr.toggled()
        }
    }

    Component.onCompleted: {
        pageStack.parent = contentHost
        pageStack.anchors.fill = contentHost
        pageStack.push(homePageComponent)
    }

    function toggleMaximizeRestore() {
        if (root.visibility === Window.Maximized) {
            root.showNormal()
        } else if (root.visibility !== Window.FullScreen) {
            root.showMaximized()
        }
    }

    function clearTextInputFocus() {
        if (root.textInputFocused && root.activeFocusItem) {
            root.activeFocusItem.focus = false
        }
    }

    Timer {
        id: couchTransitionTimer
        interval: 400
        repeat: false
        onTriggered: root.couchTransitioning = false
    }

    function enterCouchMode() {
        root.clearTextInputFocus()
        if (root.couchMode) {
            return
        }
        root.miniPlayerMode = false
        root.couchTransitioning = true
        couchTransitionTimer.restart()
        nowPlayingSheet.activeTab = 1
        nowPlayingSheet.sidePanelOpen = true
        root.nowPlayingOpen = true
        root.couchMode = true
        appController.setWindowFullScreenPreservingState(root, true)
    }

    function exitCouchMode() {
        if (!root.couchMode) {
            return
        }
        root.couchTransitioning = true
        root.couchMode = false
        couchTransitionTimer.restart()
        appController.setWindowFullScreenPreservingState(root, false)
    }

    function toggleCouchMode() {
        if (root.couchMode) {
            root.exitCouchMode()
        } else {
            root.enterCouchMode()
        }
    }

    onVisibilityChanged: function(vis) {
        if (root.couchMode && !root.couchTransitioning
                && vis !== Window.FullScreen && vis !== Window.Hidden) {
            root.couchMode = false
        }
    }

    function handleWindowClose() {
        if (ytmSettings.closeToTray) {
            root.hide()
        } else {
            Qt.quit()
        }
    }

    onClosing: function(close) {
        if (ytmSettings.closeToTray) {
            close.accepted = false
            root.hide()
        } else {
            close.accepted = true
            Qt.quit()
        }
    }

    function navEntriesEqual(a, b) {
        if (!a || !b || a.type !== b.type) {
            return false
        }
        if (a.type === "section") {
            return a.navIndex === b.navIndex
        }
        return a.browseId === b.browseId && (a.params || "") === (b.params || "")
    }

    function pushNavHistory(nextEntry) {
        if (root.restoringNavHistory) {
            root.currentNavEntry = nextEntry
            return
        }
        if (root.navEntriesEqual(root.currentNavEntry, nextEntry)) {
            return
        }
        const back = root.navBackStack.slice()
        if (root.currentNavEntry) {
            back.push(root.currentNavEntry)
            if (back.length > 50) {
                back.shift()
            }
        }
        root.navBackStack = back
        root.navForwardStack = []
        root.currentNavEntry = nextEntry
    }

    function applyNavEntry(entry, tryPopIfSameSection) {
        if (!entry) {
            return
        }
        root.restoringNavHistory = true
        if (entry.type === "detail") {
            root.openBrowseDetail(entry.browseId, entry.params || "")
        } else if (tryPopIfSameSection
                   && pageStack.depth > 1
                   && entry.navIndex === root.currentNavIndex) {
            root.activeDetailBrowseId = ""
            pageStack.pop()
            root.currentNavEntry = entry
        } else {
            root.navigateToSection(entry.navIndex)
        }
        root.restoringNavHistory = false
    }

    function navigateBack() {
        if (root.couchMode) {
            root.exitCouchMode()
            return true
        }
        if (root.nowPlayingOpen) {
            root.nowPlayingOpen = false
            return true
        }
        if (root.navBackStack.length > 0) {
            const back = root.navBackStack.slice()
            const target = back.pop()
            const fwd = root.navForwardStack.slice()
            if (root.currentNavEntry) {
                fwd.push(root.currentNavEntry)
            }
            root.navBackStack = back
            root.navForwardStack = fwd
            root.applyNavEntry(target, true)
            return true
        }
        if (pageStack.depth > 1) {
            root.activeDetailBrowseId = ""
            pageStack.pop()
            root.currentNavEntry = { type: "section", navIndex: root.currentNavIndex }
            return true
        }
        return false
    }

    function navigateForward() {
        if (root.couchMode || root.nowPlayingOpen || root.navForwardStack.length === 0) {
            return false
        }
        const fwd = root.navForwardStack.slice()
        const target = fwd.pop()
        const back = root.navBackStack.slice()
        if (root.currentNavEntry) {
            back.push(root.currentNavEntry)
        }
        root.navForwardStack = fwd
        root.navBackStack = back
        root.applyNavEntry(target, false)
        return true
    }

    function handleMouseBack() {
        if (root.modalDialogOpen || root.miniPlayerMode) {
            return
        }
        root.navigateBack()
    }

    function handleMouseForward() {
        if (root.modalDialogOpen || root.miniPlayerMode) {
            return
        }
        root.navigateForward()
    }

    function refreshCurrentView() {
        if (pageStack.currentItem && pageStack.currentItem.objectName === "detailPage") {
            const bId = appController.detailHeader.browseId || ""
            if (bId.length > 0) {
                appController.openDetail(bId, "")
            }
            return
        }
        if (root.currentNavIndex === 0) {
            appController.loadHome()
            return
        }
        if (root.currentNavIndex === 11) {
            appController.loadListeningStats()
            return
        }
        const libTab = libraryTabForNavIndex(root.currentNavIndex)
        if (libTab >= 0) {
            appController.loadLibraryTab(libTab)
            if (libTab === 1) {
                appController.refreshUserPlaylists()
            }
        }
    }

    function navigateToSection(index) {
        root.clearTextInputFocus()
        if (root.couchMode) {
            root.exitCouchMode()
        }
        if (pageStack.currentItem && pageStack.currentItem.objectName === "searchPage"
                && pageStack.currentItem.flickable) {
            root.savedSearchScrollY = pageStack.currentItem.flickable.contentY
        }
        nowPlayingOpen = false
        root.activeDetailBrowseId = ""
        root.pushNavHistory({ type: "section", navIndex: index })
        currentNavIndex = index
        const libTab = libraryTabForNavIndex(index)
        if (libTab >= 0) {
            if (pageStack.depth === 1 && pageStack.currentItem && pageStack.currentItem.objectName === "libraryPage") {
                appController.loadLibraryTab(libTab)
            } else {
                pageStack.clear()
                pageStack.push(libraryPageComponent)
                appController.loadLibraryTab(libTab)
            }
            return
        }
        pageStack.clear()
        switch (index) {
        case 0:
            pageStack.push(homePageComponent)
            break
        case 1:
            pageStack.push(searchPageComponent)
            break
        case 8:
            pageStack.push(settingsPageComponent)
            break
        case 9:
            pageStack.push(discoverPageComponent)
            break
        case 11:
            pageStack.push(statsPageComponent)
            break
        }
    }

    function openSearchAndFocus() {
        if (root.couchMode) {
            root.exitCouchMode()
        }
        nowPlayingOpen = false
        if (currentNavIndex === 1 && pageStack.currentItem && pageStack.currentItem.objectName === "searchPage") {
            if (typeof pageStack.currentItem.focusSearchInput === "function") {
                pageStack.currentItem.focusSearchInput(true)
            }
            return
        }
        navigateToSection(1)
        if (pageStack.currentItem && typeof pageStack.currentItem.focusSearchInput === "function") {
            Qt.callLater(function() {
                if (pageStack.currentItem && typeof pageStack.currentItem.focusSearchInput === "function") {
                    pageStack.currentItem.focusSearchInput(true)
                }
            })
        }
    }

    function openBrowseDetail(browseId, params) {
        root.clearTextInputFocus()
        if (root.couchMode) {
            root.exitCouchMode()
        }
        nowPlayingOpen = false
        root.activeDetailBrowseId = browseId || ""
        root.pushNavHistory({ type: "detail", browseId: browseId, params: params || "" })
        if (!(pageStack.currentItem && pageStack.currentItem.objectName === "detailPage")) {
            pageStack.push(detailPageComponent)
        }
        appController.openDetail(browseId, params || "")
    }

    function openPlaylistPicker(track) {
        if (!authManager.signedIn) {
            authDialog.open()
            return
        }
        playlistPickerDialog.targetTrack = track
        playlistPickerDialog.targetVideoId = track.videoId
        playlistPickerDialog.targetTrackTitle = track.title
        playlistPickerDialog.open()
    }

    function openSwitchVersion(track) {
        appController.searchTrackVersions(track)
        switchVersionDialog.open()
    }

    Connections {
        target: appController
        function onStatusToastRequested(message) {
            root.showPassiveNotification(message)
        }
        function onNavigateToDetailRequested(title) {
            root.nowPlayingOpen = false
            if (!(pageStack.currentItem && pageStack.currentItem.objectName === "detailPage")) {
                pageStack.push(detailPageComponent)
            }
        }
    }

    Connections {
        target: playbackController
        function onErrorChanged() {
            if (playbackController.errorMessage.length > 0) {
                root.showPassiveNotification(playbackController.errorMessage, "long")
            }
        }
    }

    pageStack.columnView.columnResizeMode: Kirigami.ColumnView.SingleColumn
    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.None

    // Opaque interior backing prevents semi-transparent hairlines or HiDPI seams from leaking desktop;
    // WindowCornerMask still erases only the four 10px outer corner spandrels.
    Rectangle {
        anchors.fill: parent
        color: Theme.bgCanvas
        visible: !root.miniPlayerMode

        Rectangle {
            anchors.fill: parent
            visible: Theme.isGlass && Theme.hasTrackColor
            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop { position: 0.0; color: Theme.withAlpha(Theme.ambientColor, 0.14) }
                GradientStop { position: 0.36; color: Theme.withAlpha(Theme.ambientColor, 0.04) }
                GradientStop { position: 0.72; color: "transparent" }
            }
        }
    }

    // Desktop layout: [Sidebar | (HeaderBar + Main Content)] stacked above full-width PlayerBar
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        visible: !root.miniPlayerMode

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Left Navigation Sidebar
            Rectangle {
                id: sidebar
                visible: !root.couchMode
                Layout.preferredWidth: root.navCollapsed ? Theme.sidebarCollapsedWidth : Theme.sidebarWidth
                Layout.minimumWidth: Layout.preferredWidth
                Layout.fillHeight: true
                color: Theme.bgSidebar

                Behavior on Layout.preferredWidth {
                    NumberAnimation { duration: 150; easing.type: Theme.easeStandard }
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    // Compact Brand Header with top Collapse/Expand toggle (draggable for frameless window)
                    Item {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.headerHeight

                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton
                            property real pressX: 0
                            property real pressY: 0
                            property bool dragStarted: false

                            onPressed: function(mouse) {
                                pressX = mouse.x
                                pressY = mouse.y
                                dragStarted = false
                            }
                            onPositionChanged: function(mouse) {
                                if (pressed && !dragStarted && (Math.abs(mouse.x - pressX) > 3 || Math.abs(mouse.y - pressY) > 3)) {
                                    dragStarted = true
                                    root.startSystemMove()
                                }
                            }
                            onDoubleClicked: {
                                dragStarted = false
                                root.toggleMaximizeRestore()
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: root.navCollapsed ? 0 : 12
                            anchors.rightMargin: root.navCollapsed ? 0 : 8
                            spacing: 8

                            Item {
                                visible: !root.navCollapsed
                                Layout.preferredWidth: Theme.px(20)
                                Layout.preferredHeight: Theme.px(20)

                                Kirigami.Icon {
                                    anchors.centerIn: parent
                                    width: Theme.px(20)
                                    height: Theme.px(20)
                                    source: "org.kde.kytmusic"
                                }
                            }

                            Controls.Label {
                                visible: !root.navCollapsed
                                Layout.fillWidth: true
                                text: i18n("KytMusic")
                                color: Theme.textPrimary
                                font.pixelSize: Theme.px(14)
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }

                            Item {
                                id: collapseHeaderBtn
                                z: 2
                                Layout.fillWidth: root.navCollapsed
                                Layout.preferredWidth: root.navCollapsed ? -1 : Theme.px(28)
                                Layout.preferredHeight: Theme.px(28)
                                Layout.alignment: Qt.AlignVCenter

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: Theme.px(28)
                                    height: Theme.px(28)
                                    radius: Theme.radiusControl
                                    color: collapseHdrMouse.containsMouse ? Theme.hoverOverlayStrong : "transparent"
                                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                }

                                Kirigami.Icon {
                                    anchors.centerIn: parent
                                    width: Theme.px(15)
                                    height: Theme.px(15)
                                    source: root.navCollapsed ? "sidebar-expand" : "sidebar-collapse"
                                    color: collapseHdrMouse.containsMouse ? Theme.textPrimary : Theme.textMuted
                                }

                                MouseArea {
                                    id: collapseHdrMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.navCollapsed = !root.navCollapsed
                                }

                                Controls.ToolTip.text: root.navCollapsed ? i18n("Expand sidebar") : i18n("Collapse sidebar")
                                Controls.ToolTip.visible: collapseHdrMouse.containsMouse
                                Controls.ToolTip.delay: 400
                            }
                        }
                    }

                    // Single Unified Scrollable Sidebar Body (Browse + Library + More + Merged Playlists)
                    Flickable {
                        id: sidebarNavFlick
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentWidth: width
                        contentHeight: sidebarNavCol.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds

                        HoverHandler {
                            id: sidebarNavHover
                        }

                        Controls.ScrollBar.vertical: Controls.ScrollBar {
                            policy: Controls.ScrollBar.AsNeeded
                            opacity: sidebarNavHover.hovered ? 0.85 : 0.0
                            Behavior on opacity { NumberAnimation { duration: Theme.durFast } }
                        }

                        ColumnLayout {
                            id: sidebarNavCol
                            width: sidebarNavFlick.width
                            spacing: 1

                            SidebarSectionHeader {
                                title: i18n("Browse")
                                Layout.topMargin: 4
                            }

                            Repeater {
                                model: [
                                    { idx: 0, label: i18n("Home"), icon: "go-home" },
                                    { idx: 1, label: i18n("Search"), icon: "edit-find" },
                                    { idx: 9, label: i18n("Discover"), icon: "compass" }
                                ]
                                delegate: SidebarNavItem {
                                    required property var modelData
                                    label: modelData.label
                                    iconName: modelData.icon
                                    active: !root.showingDetailPage && root.currentNavIndex === modelData.idx
                                    collapsed: root.navCollapsed
                                    onTriggered: root.navigateToSection(modelData.idx)
                                }
                            }

                            Rectangle {
                                visible: root.navCollapsed
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                Layout.leftMargin: 14
                                Layout.rightMargin: 14
                                Layout.topMargin: 4
                                Layout.bottomMargin: 4
                                color: Theme.hairline
                                opacity: 0.7
                            }

                            SidebarSectionHeader {
                                title: i18n("Library")
                                collapsible: true
                                sectionCollapsed: ytmSettings.sidebarLibraryCollapsed
                                onToggled: {
                                    ytmSettings.sidebarLibraryCollapsed = !ytmSettings.sidebarLibraryCollapsed
                                    ytmSettings.save()
                                }
                            }

                            Repeater {
                                model: (root.navCollapsed || !ytmSettings.sidebarLibraryCollapsed)
                                       ? [
                                           { idx: 2, label: i18n("Liked Songs"), icon: "love" },
                                           { idx: 4, label: i18n("Albums"), icon: "media-album-cover" },
                                           { idx: 3, label: i18n("Playlists"), icon: "view-media-playlist" },
                                           { idx: 10, label: i18n("Downloads"), icon: "download" }
                                       ]
                                       : []
                                delegate: SidebarNavItem {
                                    required property var modelData
                                    label: modelData.label
                                    iconName: modelData.icon
                                    active: !root.showingDetailPage && root.currentNavIndex === modelData.idx
                                    collapsed: root.navCollapsed
                                    onTriggered: root.navigateToSection(modelData.idx)
                                }
                            }

                            Rectangle {
                                visible: root.navCollapsed
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                Layout.leftMargin: 14
                                Layout.rightMargin: 14
                                Layout.topMargin: 4
                                Layout.bottomMargin: 4
                                color: Theme.hairline
                                opacity: 0.7
                            }

                            SidebarSectionHeader {
                                title: i18n("More")
                                collapsible: true
                                sectionCollapsed: ytmSettings.sidebarMoreCollapsed
                                onToggled: {
                                    ytmSettings.sidebarMoreCollapsed = !ytmSettings.sidebarMoreCollapsed
                                    ytmSettings.save()
                                }
                            }

                            Repeater {
                                model: (root.navCollapsed || !ytmSettings.sidebarMoreCollapsed)
                                       ? [
                                           { idx: 6, label: i18n("History"), icon: "document-open-recent" },
                                           { idx: 11, label: i18n("Stats"), icon: "view-statistics" },
                                           { idx: 7, label: i18n("Uploads"), icon: "cloud-upload" }
                                       ]
                                       : []
                                delegate: SidebarNavItem {
                                    required property var modelData
                                    label: modelData.label
                                    iconName: modelData.icon
                                    active: !root.showingDetailPage && root.currentNavIndex === modelData.idx
                                    collapsed: root.navCollapsed
                                    onTriggered: root.navigateToSection(modelData.idx)
                                }
                            }

                            SidebarSectionHeader {
                                visible: !root.navCollapsed && root.mergedSidebarPlaylists.length > 0
                                title: i18n("Playlists")
                                collapsible: true
                                sectionCollapsed: ytmSettings.sidebarPlaylistsCollapsed
                                onToggled: {
                                    ytmSettings.sidebarPlaylistsCollapsed = !ytmSettings.sidebarPlaylistsCollapsed
                                    ytmSettings.save()
                                }
                            }

                            Repeater {
                                model: (!root.navCollapsed && !ytmSettings.sidebarPlaylistsCollapsed)
                                       ? root.mergedSidebarPlaylists
                                       : []
                                delegate: Item {
                                    id: mergedPlRow
                                    required property var modelData
                                    readonly property bool pinned: mergedPlRow.modelData.isPinnedEntry === true
                                                                   || ((appController.pinnedPlaylists.length >= 0)
                                                                       && appController.isPlaylistPinned(mergedPlRow.modelData.browseId || ""))
                                    readonly property bool isActivePlaylist: root.isSidebarPlaylistActive(mergedPlRow.modelData)

                                    Layout.fillWidth: true
                                    Layout.leftMargin: 8
                                    Layout.rightMargin: 8
                                    implicitHeight: Theme.px(30)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusNav
                                        color: mergedPlRow.isActivePlaylist
                                               ? Theme.accentSubtle
                                               : (plRowMouse.containsMouse ? Theme.hoverOverlay : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                    }

                                    Rectangle {
                                        width: 3
                                        height: 16
                                        radius: 2
                                        color: Theme.accent
                                        anchors.left: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        visible: mergedPlRow.isActivePlaylist
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.px(10)
                                        anchors.rightMargin: Theme.px(10)
                                        spacing: Theme.px(8)

                                        Kirigami.Icon {
                                            source: mergedPlRow.modelData.isPinnedEntry ? "pin" : "view-media-playlist"
                                            Layout.preferredWidth: Theme.px(14)
                                            Layout.preferredHeight: Theme.px(14)
                                            color: mergedPlRow.isActivePlaylist
                                                   ? Theme.accent
                                                   : (mergedPlRow.modelData.isPinnedEntry
                                                      ? (plRowMouse.containsMouse ? Theme.accent : Theme.withAlpha(Theme.accent, 0.85))
                                                      : (plRowMouse.containsMouse ? Theme.textPrimary : Theme.textMuted))
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: mergedPlRow.modelData.title || ""
                                            color: mergedPlRow.isActivePlaylist
                                                   ? Theme.textPrimary
                                                   : (plRowMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                                            font.pixelSize: Theme.fontSm
                                            font.weight: mergedPlRow.isActivePlaylist ? Font.DemiBold : Font.Normal
                                            elide: Text.ElideRight
                                        }
                                    }

                                    MouseArea {
                                        id: plRowMouse
                                        anchors.fill: parent
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: function(mouse) {
                                            if (mouse.button === Qt.RightButton) {
                                                plRowMenuLoader.active = true
                                                if (plRowMenuLoader.item) {
                                                    plRowMenuLoader.item.popup()
                                                }
                                            } else {
                                                root.openBrowseDetail(mergedPlRow.modelData.browseId || "", "")
                                            }
                                        }
                                    }

                                    Loader {
                                        id: plRowMenuLoader
                                        active: false
                                        sourceComponent: Controls.Menu {
                                            Controls.MenuItem {
                                                text: i18n("Open Playlist")
                                                icon.name: "document-open"
                                                onTriggered: root.openBrowseDetail(mergedPlRow.modelData.browseId || "", "")
                                            }
                                            Controls.MenuItem {
                                                text: mergedPlRow.pinned ? i18n("Unpin from Sidebar") : i18n("Pin to Sidebar")
                                                icon.name: mergedPlRow.pinned ? "window-unpin" : "pin"
                                                onTriggered: appController.togglePinPlaylist(mergedPlRow.modelData)
                                            }
                                        }
                                    }
                                }
                            }

                            Item { Layout.preferredHeight: 6 }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        Layout.leftMargin: 12
                        Layout.rightMargin: 12
                        color: Theme.hairline
                        opacity: 0.7
                    }

                    // Compact Bottom Footer: Account/Anon + Settings Gear in one row (or stacked icons when collapsed)
                    ColumnLayout {
                        visible: root.navCollapsed
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        Layout.bottomMargin: 8
                        spacing: 4

                        SidebarNavItem {
                            label: authManager.anonymousMode
                                   ? (authManager.hasSavedAccounts
                                      ? i18n("Swap back to %1", authManager.savedAccountLabel)
                                      : i18n("Exit Anonymous mode"))
                                   : i18n("Quick swap to Anonymous mode (doesn't save)")
                            iconName: authManager.anonymousMode ? "view-private" : "system-switch-user"
                            active: authManager.anonymousMode
                            collapsed: true
                            iconTint: authManager.anonymousMode ? Theme.anonymousAccent : Theme.textSecondary
                            onTriggered: authManager.toggleAnonymousMode()
                        }

                        SidebarNavItem {
                            label: authManager.anonymousMode
                                   ? i18n("Anonymous")
                                   : (authManager.signedIn ? authManager.activeAccountLabel : i18n("Sign in"))
                            iconName: authManager.anonymousMode
                                      ? "view-private"
                                      : (authManager.signedIn ? "user-identity" : "dialog-password")
                            active: false
                            collapsed: true
                            iconTint: authManager.anonymousMode
                                      ? Theme.anonymousAccent
                                      : (authManager.signedIn ? Theme.accent : Theme.textSecondary)
                            onTriggered: (authManager.signedIn || authManager.anonymousMode)
                                         ? root.navigateToSection(8)
                                         : authDialog.open()
                        }

                        SidebarNavItem {
                            label: i18n("Settings")
                            iconName: "configure"
                            active: !root.showingDetailPage && root.currentNavIndex === 8
                            collapsed: true
                            onTriggered: root.navigateToSection(8)
                        }
                    }

                    RowLayout {
                        visible: !root.navCollapsed
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        Layout.rightMargin: 8
                        Layout.topMargin: 6
                        Layout.bottomMargin: 8
                        spacing: 4

                        // Compact Account Pill + Anonymous Quick Swap
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: Theme.px(36)

                            Rectangle {
                                anchors.fill: parent
                                radius: Theme.radiusNav
                                color: authManager.anonymousMode
                                       ? (acctMouse.containsMouse ? Theme.withAlpha(Theme.anonymousAccent, 0.22) : Theme.anonymousSubtle)
                                       : (acctMouse.containsMouse ? Theme.hoverOverlay : "transparent")
                                Behavior on color { ColorAnimation { duration: Theme.durFast } }
                            }

                            MouseArea {
                                id: acctMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: (authManager.signedIn || authManager.anonymousMode)
                                           ? root.navigateToSection(8)
                                           : authDialog.open()
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 4
                                spacing: 7

                                Rectangle {
                                    Layout.preferredWidth: Theme.px(22)
                                    Layout.preferredHeight: Theme.px(22)
                                    radius: Theme.radiusPill
                                    color: authManager.anonymousMode
                                           ? Theme.anonymousSubtle
                                           : (authManager.signedIn ? Theme.accentSubtle : Theme.glassSurface)

                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        width: Theme.px(12)
                                        height: Theme.px(12)
                                        source: authManager.anonymousMode
                                                ? "view-private"
                                                : (authManager.signedIn ? "user-identity" : "dialog-password")
                                        color: authManager.anonymousMode
                                               ? Theme.anonymousAccent
                                               : (authManager.signedIn ? Theme.accent : Theme.textSecondary)
                                    }
                                }

                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: authManager.anonymousMode
                                          ? i18n("Anonymous")
                                          : (authManager.signedIn ? authManager.activeAccountLabel : i18n("Sign in"))
                                    color: authManager.anonymousMode ? Theme.anonymousAccent : Theme.textPrimary
                                    font.pixelSize: Theme.fontSm
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                }

                                Item {
                                    id: quickSwapBtn
                                    z: 2
                                    Layout.preferredWidth: Theme.px(26)
                                    Layout.preferredHeight: Theme.px(26)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusControl
                                        color: quickSwapMouse.containsMouse
                                               ? (authManager.anonymousMode
                                                  ? Theme.withAlpha(Theme.anonymousAccent, 0.28)
                                                  : Theme.hoverOverlayStrong)
                                               : (authManager.anonymousMode ? Theme.withAlpha(Theme.anonymousAccent, 0.14) : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                    }

                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        width: Theme.px(14)
                                        height: Theme.px(14)
                                        source: authManager.anonymousMode ? "system-switch-user" : "view-private"
                                        color: authManager.anonymousMode
                                               ? Theme.anonymousAccent
                                               : (quickSwapMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                                    }

                                    MouseArea {
                                        id: quickSwapMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: authManager.toggleAnonymousMode()
                                    }

                                    Controls.ToolTip.text: authManager.anonymousMode
                                                           ? (authManager.hasSavedAccounts
                                                              ? i18n("Swap back to %1", authManager.savedAccountLabel)
                                                              : i18n("Exit Anonymous mode"))
                                                           : i18n("Quick swap to Anonymous mode (doesn't save)")
                                    Controls.ToolTip.visible: quickSwapMouse.containsMouse
                                    Controls.ToolTip.delay: 300
                                }
                            }
                        }

                        // Compact Settings Gear Button
                        Item {
                            id: footerSettingsBtn
                            Layout.preferredWidth: Theme.px(32)
                            Layout.preferredHeight: Theme.px(32)

                            Rectangle {
                                anchors.fill: parent
                                radius: Theme.radiusControl
                                color: (!root.showingDetailPage && root.currentNavIndex === 8)
                                       ? Theme.accentSubtle
                                       : (footerSettingsMouse.containsMouse ? Theme.hoverOverlayStrong : "transparent")
                                Behavior on color { ColorAnimation { duration: Theme.durFast } }
                            }

                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Theme.iconMd
                                height: Theme.iconMd
                                source: "configure"
                                color: (!root.showingDetailPage && root.currentNavIndex === 8)
                                       ? Theme.accent
                                       : (footerSettingsMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                            }

                            MouseArea {
                                id: footerSettingsMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.navigateToSection(8)
                            }

                            Controls.ToolTip.text: i18n("Settings")
                            Controls.ToolTip.visible: footerSettingsMouse.containsMouse
                            Controls.ToolTip.delay: 300
                        }
                    }
                }

                Rectangle {
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    width: 1
                    color: Theme.hairline
                    opacity: 0.75
                }
            }

            // Right Column: Seamless 48px HeaderBar + PageStack / NowPlayingSheet
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                HeaderBar {
                    id: headerBar
                    visible: !root.couchMode
                    Layout.fillWidth: true
                    windowRef: root
                    showWindowControls: root.customFrameActive && root.visibility !== Window.FullScreen
                    isMaximized: root.visibility === Window.Maximized
                    pageTitle: root.currentPageTitle
                    canGoBack: root.canGoBack
                    canGoForward: root.canGoForward
                    anonymousMode: authManager.anonymousMode
                    showRefresh: !root.nowPlayingOpen && (root.currentNavIndex === 0
                                                          || (root.currentNavIndex >= 2 && root.currentNavIndex <= 7)
                                                          || root.currentNavIndex === 10
                                                          || root.currentNavIndex === 11
                                                          || (pageStack.currentItem && pageStack.currentItem.objectName === "detailPage"))
                    showNewPlaylist: !root.nowPlayingOpen
                                     && root.currentNavIndex === 3
                                     && !(pageStack.currentItem && pageStack.currentItem.objectName === "detailPage")
                    newPlaylistEnabled: authManager.signedIn
                    onBackRequested: root.navigateBack()
                    onForwardRequested: root.navigateForward()
                    onAnonymousBadgeClicked: authManager.toggleAnonymousMode()
                    onRefreshRequested: root.refreshCurrentView()
                    onNewPlaylistRequested: {
                        if (pageStack.currentItem && typeof pageStack.currentItem.openCreatePlaylistDialog === "function") {
                            pageStack.currentItem.openCreatePlaylistDialog()
                        }
                    }
                    onMinimizeRequested: root.showMinimized()
                    onMaximizeRestoreRequested: root.toggleMaximizeRestore()
                    onCloseRequested: root.handleWindowClose()
                }

                Rectangle {
                    id: contentHost
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: Theme.bgCanvas
                    clip: true

                    NowPlayingSheet {
                        id: nowPlayingSheet
                        anchors.fill: parent
                        z: 10
                        visible: !root.miniPlayerMode && (root.nowPlayingOpen || root.couchMode)
                        couchMode: root.couchMode
                        onCloseRequested: {
                            root.exitCouchMode()
                            root.nowPlayingOpen = false
                        }
                        onToggleCouchMode: root.toggleCouchMode()
                        onOpenBrowse: function(bId, p) { root.openBrowseDetail(bId, p) }
                        onSwitchVersionRequested: function(t) { root.openSwitchVersion(t) }
                    }
                }
            }
        }

        // Full-width Persistent Bottom Player Bar
        PlayerBar {
            id: playerBar
            Layout.fillWidth: true
            visible: !root.miniPlayerMode && !root.couchMode
            nowPlayingOpen: root.nowPlayingOpen
            sidePanelOpen: nowPlayingSheet.sidePanelOpen
            activeNowPlayingTab: nowPlayingSheet.activeTab
            onToggleNowPlaying: {
                if (!root.nowPlayingOpen) {
                    root.clearTextInputFocus()
                }
                root.nowPlayingOpen = !root.nowPlayingOpen
            }
            onOpenNowPlayingTab: function(idx) {
                if (root.nowPlayingOpen && nowPlayingSheet.sidePanelOpen && nowPlayingSheet.activeTab === idx) {
                    nowPlayingSheet.sidePanelOpen = false
                } else {
                    root.clearTextInputFocus()
                    nowPlayingSheet.activeTab = idx
                    nowPlayingSheet.sidePanelOpen = true
                    root.nowPlayingOpen = true
                }
            }
            onOpenEqualizer: equalizerDialog.open()
            onOpenMiniPlayer: root.miniPlayerMode = true
            onOpenArtist: function(bId) { root.openBrowseDetail(bId, "") }
            onOpenAlbum: function(bId) { root.openBrowseDetail(bId, "") }
        }
    }

    // Mini Player overlay
    MiniPlayerView {
        anchors.fill: parent
        z: 20
        visible: root.miniPlayerMode
        windowRef: root
        showWindowControls: root.customFrameActive && root.visibility !== Window.FullScreen
        onExpandRequested: root.miniPlayerMode = false
        onCloseRequested: root.handleWindowClose()
    }

    Shortcut {
        sequence: "Space"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive && playbackController.hasTrack
        onActivated: playbackController.togglePlayPause()
    }

    Shortcut {
        sequence: "Left"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive && playbackController.hasTrack && mpvController.duration > 0
        onActivated: mpvController.seek(Math.max(0.0, mpvController.position - 5.0))
    }

    Shortcut {
        sequence: "Right"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive && playbackController.hasTrack && mpvController.duration > 0
        onActivated: mpvController.seek(Math.min(mpvController.duration, mpvController.position + 5.0))
    }

    Shortcut {
        sequence: "Up"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive
        onActivated: mpvController.setVolume(Math.min(100, mpvController.volume + 5))
    }

    Shortcut {
        sequence: "Down"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive
        onActivated: mpvController.setVolume(Math.max(0, mpvController.volume - 5))
    }

    Shortcut {
        sequence: "M"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive
        onActivated: mpvController.setMuted(!mpvController.muted)
    }

    Shortcut {
        sequence: "L"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive && playbackController.hasTrack
        onActivated: playbackController.toggleLikeCurrent()
    }

    Shortcut {
        sequence: "S"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive
        onActivated: queueManager.toggleShuffle()
    }

    Shortcut {
        sequence: "R"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive
        onActivated: queueManager.cycleRepeatMode()
    }

    Shortcut {
        sequence: "N"
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive && !root.miniPlayerMode
        onActivated: {
            if (root.couchMode) {
                root.exitCouchMode()
                root.nowPlayingOpen = false
            } else {
                root.nowPlayingOpen = !root.nowPlayingOpen
            }
        }
    }

    Shortcut {
        sequences: ["F", "F11"]
        context: Qt.WindowShortcut
        enabled: root.singleKeyShortcutsActive && !root.miniPlayerMode
        onActivated: root.toggleCouchMode()
    }

    Shortcut {
        sequences: ["?", "F1"]
        context: Qt.WindowShortcut
        enabled: ytmSettings.enableKeyboardShortcuts
                 && !root.textInputFocused
                 && !authDialog.opened
                 && !equalizerDialog.opened
                 && !playlistPickerDialog.opened
                 && !switchVersionDialog.opened
                 && !nowPlayingSheet.dialogOpen
        onActivated: shortcutsDialog.opened ? shortcutsDialog.close() : shortcutsDialog.open()
    }

    Shortcut {
        sequence: "Escape"
        context: Qt.WindowShortcut
        enabled: (root.textInputFocused || root.nowPlayingOpen || root.couchMode)
                 && !root.miniPlayerMode
                 && !root.modalDialogOpen
        onActivated: {
            if (root.nowPlayingOpen && nowPlayingSheet.lyricsSearchOpen) {
                root.clearTextInputFocus()
                nowPlayingSheet.lyricsSearchOpen = false
            } else if (root.textInputFocused) {
                if (pageStack.currentItem
                        && typeof pageStack.currentItem.closeSuggestionsIfOpen === "function"
                        && pageStack.currentItem.closeSuggestionsIfOpen()) {
                    return
                }
                root.clearTextInputFocus()
            } else if (nowPlayingSheet.lyricsPickerOpen) {
                nowPlayingSheet.lyricsPickerOpen = false
            } else if (root.couchMode) {
                root.exitCouchMode()
            } else {
                root.nowPlayingOpen = false
            }
        }
    }

    Shortcut {
        sequence: "Alt+Left"
        context: Qt.WindowShortcut
        enabled: root.canGoBack && !root.miniPlayerMode
        onActivated: root.navigateBack()
    }

    Shortcut {
        sequence: "Alt+Right"
        context: Qt.WindowShortcut
        enabled: root.canGoForward && !root.miniPlayerMode
        onActivated: root.navigateForward()
    }

    Shortcut {
        sequences: ["Ctrl+K", "Ctrl+F"]
        context: Qt.WindowShortcut
        enabled: !root.miniPlayerMode
                 && !root.modalDialogOpen
        onActivated: root.openSearchAndFocus()
    }

    // Edge & Corner Resize Handles (disabled when maximized/fullscreen or using system frame)
    Item {
        id: resizeHandles
        objectName: "resizeHandles"
        anchors.fill: parent
        z: 70
        visible: root.customFrameActive && !root.isMaximizedOrFullScreen

        MouseArea { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 10; anchors.rightMargin: 10; height: 6; cursorShape: Qt.SizeVerCursor; acceptedButtons: Qt.LeftButton; onPressed: root.startSystemResize(Qt.TopEdge) }
        MouseArea { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 10; anchors.rightMargin: 10; height: 6; cursorShape: Qt.SizeVerCursor; acceptedButtons: Qt.LeftButton; onPressed: root.startSystemResize(Qt.BottomEdge) }
        MouseArea { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.topMargin: 10; anchors.bottomMargin: 10; width: 6; cursorShape: Qt.SizeHorCursor; acceptedButtons: Qt.LeftButton; onPressed: root.startSystemResize(Qt.LeftEdge) }
        MouseArea { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.topMargin: 10; anchors.bottomMargin: 10; width: 6; cursorShape: Qt.SizeHorCursor; acceptedButtons: Qt.LeftButton; onPressed: root.startSystemResize(Qt.RightEdge) }
        MouseArea { anchors.top: parent.top; anchors.left: parent.left; width: 10; height: 10; cursorShape: Qt.SizeFDiagCursor; acceptedButtons: Qt.LeftButton; onPressed: root.startSystemResize(Qt.TopEdge | Qt.LeftEdge) }
        MouseArea { anchors.top: parent.top; anchors.right: parent.right; width: 10; height: 10; cursorShape: Qt.SizeBDiagCursor; acceptedButtons: Qt.LeftButton; onPressed: root.startSystemResize(Qt.TopEdge | Qt.RightEdge) }
        MouseArea { anchors.bottom: parent.bottom; anchors.left: parent.left; width: 10; height: 10; cursorShape: Qt.SizeBDiagCursor; acceptedButtons: Qt.LeftButton; onPressed: root.startSystemResize(Qt.BottomEdge | Qt.LeftEdge) }
        MouseArea { anchors.bottom: parent.bottom; anchors.right: parent.right; width: 10; height: 10; cursorShape: Qt.SizeFDiagCursor; acceptedButtons: Qt.LeftButton; onPressed: root.startSystemResize(Qt.BottomEdge | Qt.RightEdge) }
    }

    // 1px Breeze Dark Frameless Window Border & Corner Cutout
    Rectangle {
        anchors.fill: parent
        z: 1000001
        visible: root.windowCornerRadius > 0
        radius: root.windowCornerRadius
        color: "transparent"
        border.width: 1
        border.color: Theme.windowBorder
        antialiasing: true
    }

    WindowCornerMask {
        id: windowCornerMask
        objectName: "windowCornerMask"
        anchors.fill: parent
        z: 1000002
        visible: root.windowCornerRadius > 0
        radius: root.windowCornerRadius
    }

    Component {
        id: homePageComponent
        HomePage {
            onOpenBrowse: function(bId, p) { root.openBrowseDetail(bId, p) }
        }
    }

    Component {
        id: searchPageComponent
        SearchPage {
            initialScrollY: root.savedSearchScrollY
            onScrollYChangedByUser: function(y) { root.savedSearchScrollY = y }
            onOpenBrowse: function(bId, p) { root.openBrowseDetail(bId, p) }
            onAddTrackToPlaylist: function(t) { root.openPlaylistPicker(t) }
            onSwitchVersion: function(t) { root.openSwitchVersion(t) }
        }
    }

    Component {
        id: libraryPageComponent
        LibraryPage {
            objectName: "libraryPage"
            onOpenBrowse: function(bId, p) { root.openBrowseDetail(bId, p) }
            onOpenAuthDialog: authDialog.open()
            onOpenLikedTriage: likedTriageDialog.openTriage()
            onAddTrackToPlaylist: function(t) { root.openPlaylistPicker(t) }
            onSwitchVersion: function(t) { root.openSwitchVersion(t) }
        }
    }

    Component {
        id: detailPageComponent
        DetailPage {
            objectName: "detailPage"
            onOpenBrowse: function(bId, p) { root.openBrowseDetail(bId, p) }
            onAddTrackToPlaylist: function(t) { root.openPlaylistPicker(t) }
            onSwitchVersion: function(t) { root.openSwitchVersion(t) }
        }
    }

    Component {
        id: settingsPageComponent
        SettingsPage {
            onOpenAuthDialog: authDialog.open()
            onOpenEqualizer: equalizerDialog.open()
            onOpenShortcutsDialog: shortcutsDialog.open()
        }
    }

    Component {
        id: discoverPageComponent
        DiscoverPage {
            onOpenBrowse: function(bId, p) { root.openBrowseDetail(bId, p) }
            onAddTrackToPlaylist: function(t) { root.openPlaylistPicker(t) }
            onSwitchVersion: function(t) { root.openSwitchVersion(t) }
        }
    }

    Component {
        id: statsPageComponent
        StatsPage {
            onOpenBrowse: function(bId, p) { root.openBrowseDetail(bId, p) }
            onAddTrackToPlaylist: function(t) { root.openPlaylistPicker(t) }
            onSwitchVersion: function(t) { root.openSwitchVersion(t) }
        }
    }

    AuthDialog {
        id: authDialog
        anchors.centerIn: Controls.Overlay.overlay
    }

    EqualizerDialog {
        id: equalizerDialog
        anchors.centerIn: Controls.Overlay.overlay
    }

    LikedTriageDialog {
        id: likedTriageDialog
        anchors.centerIn: Controls.Overlay.overlay
    }

    PlaylistPickerDialog {
        id: playlistPickerDialog
        anchors.centerIn: Controls.Overlay.overlay
    }

    SwitchVersionDialog {
        id: switchVersionDialog
        anchors.centerIn: Controls.Overlay.overlay
    }

    ShortcutsDialog {
        id: shortcutsDialog
        anchors.centerIn: Controls.Overlay.overlay
    }
}
