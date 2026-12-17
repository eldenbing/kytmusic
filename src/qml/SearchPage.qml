import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Kirigami.ScrollablePage {
    id: root
    objectName: "searchPage"

    title: i18n("Search")
    leftPadding: 0
    rightPadding: 0
    topPadding: 14
    bottomPadding: 28

    background: Rectangle { color: Theme.bgCanvas }

    property real initialScrollY: 0
    signal scrollYChangedByUser(real y)
    signal openBrowse(string browseId, string params)
    signal addTrackToPlaylist(var track)
    signal switchVersion(var track)

    property bool suggestionsOpen: false
    property int highlightedSuggestionIndex: -1
    property bool suppressNextSuggest: false
    property bool restoringScroll: false

    readonly property bool hasAnyResults: appController.hasSearchTopResult
                                          || appController.searchTracksModel.count > 0
                                          || appController.searchVideosModel.count > 0
                                          || appController.searchShelvesModel.count > 0

    readonly property bool singleFilteredShelfMode: (appController.lastSearchParams || "").length > 0
                                                    && appController.searchShelvesModel.count === 1
                                                    && appController.searchTracksModel.count === 0
                                                    && appController.searchVideosModel.count === 0

    function defaultParamsForNewQuery() {
        return ytmSettings.defaultSearchFilter === "songs"
               ? appController.songsSearchParams()
               : ""
    }

    function focusSearchInput(selectAllText) {
        searchField.forceActiveFocus()
        if (selectAllText === true && searchField.text.length > 0) {
            searchField.selectAll()
        } else {
            searchField.cursorPosition = searchField.text.length
        }
    }

    function closeSuggestionsIfOpen() {
        if (suggestionsPopup.opened || root.suggestionsOpen) {
            root.suggestionsOpen = false
            root.highlightedSuggestionIndex = -1
            suggestionsPopup.close()
            return true
        }
        return false
    }

    function submitSearch(q, params) {
        const clean = (q || "").trim()
        suggestDebounce.stop()
        root.suggestionsOpen = false
        root.highlightedSuggestionIndex = -1
        suggestionsPopup.close()
        appController.clearSearchSuggestions()

        if (clean.length === 0) {
            appController.clearSearchResults()
            root.scrollYChangedByUser(0)
            searchField.forceActiveFocus()
            return
        }

        root.suppressNextSuggest = true
        searchField.text = clean
        root.suppressNextSuggest = false
        searchField.focus = false
        if (root.flickable) {
            root.flickable.contentY = 0
        }
        root.scrollYChangedByUser(0)
        appController.performSearch(clean, params !== undefined ? params : root.defaultParamsForNewQuery())
    }

    function syncSuggestionsPopup() {
        const shouldShow = root.suggestionsOpen
                           && searchField.text.trim().length >= 2
                           && appController.searchSuggestions.length > 0
                           && (searchField.activeFocus || suggestionsHover.hovered)
        if (shouldShow) {
            if (!suggestionsPopup.opened) {
                suggestionsPopup.open()
            }
        } else if (suggestionsPopup.opened) {
            suggestionsPopup.close()
        }
    }

    function topResultKindLabel(kind) {
        switch (kind) {
        case "artist": return i18n("ARTIST")
        case "album": return i18n("ALBUM")
        case "playlist": return i18n("PLAYLIST")
        case "track": return appController.searchTopResult.isVideo ? i18n("VIDEO") : i18n("SONG")
        default: return i18n("RESULT")
        }
    }

    Component.onCompleted: {
        if ((appController.lastSearchQuery || "").length > 0) {
            root.suppressNextSuggest = true
            searchField.text = appController.lastSearchQuery
            root.suppressNextSuggest = false
        }
        if (root.initialScrollY > 0 && root.flickable) {
            root.restoringScroll = true
            Qt.callLater(function() {
                if (root.flickable) {
                    const maxY = Math.max(0, root.flickable.contentHeight - root.flickable.height)
                    root.flickable.contentY = Math.min(root.initialScrollY, maxY > 0 ? maxY : root.initialScrollY)
                }
                root.restoringScroll = false
            })
        }
        if ((appController.lastSearchQuery || "").length === 0) {
            Qt.callLater(function() { root.focusSearchInput(false) })
        }
    }

    Component.onDestruction: {
        if (root.flickable) {
            root.scrollYChangedByUser(root.flickable.contentY)
        }
    }

    Timer {
        id: suggestDebounce
        interval: 200
        repeat: false
        onTriggered: {
            const q = searchField.text.trim()
            if (searchField.activeFocus && q.length >= 2) {
                appController.requestSearchSuggestions(q)
            } else {
                root.suggestionsOpen = false
                appController.clearSearchSuggestions()
                root.syncSuggestionsPopup()
            }
        }
    }

    Connections {
        target: appController
        function onSearchSuggestionsChanged() {
            root.highlightedSuggestionIndex = -1
            root.syncSuggestionsPopup()
        }
    }

    Connections {
        target: root.flickable
        ignoreUnknownSignals: true
        function onContentYChanged() {
            if (!root.restoringScroll && root.flickable) {
                root.scrollYChangedByUser(root.flickable.contentY)
            }
            if (appController.hasMoreSearch
                    && !appController.searchLoading
                    && root.flickable
                    && root.flickable.contentHeight > 0
                    && (root.flickable.contentY + root.flickable.height >= root.flickable.contentHeight - 320)) {
                appController.loadMoreSearch()
            }
        }
    }

    header: Rectangle {
        implicitHeight: Theme.px(58)
        color: Theme.bgCanvas
        z: 10

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 28
            anchors.rightMargin: 28
            spacing: 10

            Kirigami.SearchField {
                id: searchField
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.px(40)
                autoAccept: false
                focusSequences: []
                placeholderText: i18n("Search songs, albums, artists, or playlists…")
                onTextChanged: {
                    if (root.suppressNextSuggest) {
                        return
                    }
                    const q = text.trim()
                    root.highlightedSuggestionIndex = -1
                    if (!searchField.activeFocus || q.length < 2) {
                        suggestDebounce.stop()
                        root.suggestionsOpen = false
                        appController.clearSearchSuggestions()
                        root.syncSuggestionsPopup()
                        return
                    }
                    root.suggestionsOpen = true
                    suggestDebounce.restart()
                }
                onActiveFocusChanged: {
                    if (!activeFocus && !suggestionsHover.hovered) {
                        root.suggestionsOpen = false
                        root.syncSuggestionsPopup()
                    }
                }
                Keys.onDownPressed: function(event) {
                    const count = appController.searchSuggestions.length
                    if (suggestionsPopup.opened && count > 0) {
                        root.highlightedSuggestionIndex = (root.highlightedSuggestionIndex + 1) % count
                        event.accepted = true
                    } else if (searchField.text.trim().length >= 2 && count > 0) {
                        root.suggestionsOpen = true
                        root.highlightedSuggestionIndex = 0
                        root.syncSuggestionsPopup()
                        event.accepted = true
                    }
                }
                Keys.onUpPressed: function(event) {
                    const count = appController.searchSuggestions.length
                    if (suggestionsPopup.opened && count > 0) {
                        root.highlightedSuggestionIndex = root.highlightedSuggestionIndex <= 0
                                                          ? (count - 1)
                                                          : (root.highlightedSuggestionIndex - 1)
                        event.accepted = true
                    }
                }
                Keys.onEscapePressed: function(event) {
                    if (root.closeSuggestionsIfOpen()) {
                        event.accepted = true
                    } else {
                        searchField.focus = false
                        event.accepted = true
                    }
                }
                onAccepted: {
                    if (suggestionsPopup.opened
                            && root.highlightedSuggestionIndex >= 0
                            && root.highlightedSuggestionIndex < appController.searchSuggestions.length) {
                        const chosen = appController.searchSuggestions[root.highlightedSuggestionIndex]
                        root.submitSearch(chosen.query || text, root.defaultParamsForNewQuery())
                    } else {
                        root.submitSearch(text, root.defaultParamsForNewQuery())
                    }
                }

                Controls.Popup {
                    id: suggestionsPopup
                    parent: searchField
                    x: 0
                    y: searchField.height + 6
                    width: searchField.width
                    padding: 6
                    modal: false
                    focus: false
                    dim: false
                    closePolicy: Controls.Popup.CloseOnPressOutsideParent | Controls.Popup.CloseOnEscape

                    background: Kirigami.ShadowedRectangle {
                        radius: Theme.radiusNav
                        color: Theme.bgElevated
                        border.width: 1
                        border.color: Theme.border
                        shadow.size: Theme.px(20)
                        shadow.yOffset: Theme.px(8)
                        shadow.color: Theme.shadowColor
                    }

                    contentItem: Item {
                        implicitWidth: suggestionsCol.implicitWidth
                        implicitHeight: suggestionsCol.implicitHeight

                        HoverHandler {
                            id: suggestionsHover
                        }

                        ColumnLayout {
                            id: suggestionsCol
                            anchors.fill: parent
                            spacing: 2

                            Repeater {
                                model: appController.searchSuggestions
                                delegate: Item {
                                    id: sugRow
                                    required property int index
                                    required property var modelData
                                    readonly property bool activeRow: sugMouse.containsMouse
                                                                      || root.highlightedSuggestionIndex === index

                                    Layout.fillWidth: true
                                    implicitHeight: Theme.px(36)

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusControl
                                        color: sugRow.activeRow ? Theme.hoverOverlayStrong : "transparent"
                                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 10

                                        Kirigami.Icon {
                                            source: sugRow.modelData.isHistory ? "document-open-recent" : "edit-find"
                                            Layout.preferredWidth: Theme.iconSm
                                            Layout.preferredHeight: Theme.iconSm
                                            color: sugRow.activeRow ? Theme.accent : Theme.textMuted
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            text: sugRow.modelData.displayText || sugRow.modelData.query || ""
                                            color: sugRow.activeRow ? Theme.textPrimary : Theme.textSecondary
                                            font.pixelSize: Theme.fontBody
                                            elide: Text.ElideRight
                                        }
                                    }

                                    MouseArea {
                                        id: sugMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onEntered: root.highlightedSuggestionIndex = sugRow.index
                                        onClicked: root.submitSearch(
                                            sugRow.modelData.query || sugRow.modelData.displayText || "",
                                            root.defaultParamsForNewQuery())
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                implicitWidth: searchBtnLbl.implicitWidth + Theme.px(28)
                implicitHeight: Theme.px(34)
                radius: Theme.radiusPill
                color: searchField.text.trim().length > 0
                       ? (searchBtnMouse.containsMouse ? Theme.accentHover : Theme.accent)
                       : Theme.bgElevated
                opacity: searchField.text.trim().length > 0 ? 1.0 : 0.45

                Controls.Label {
                    id: searchBtnLbl
                    anchors.centerIn: parent
                    text: i18n("Search")
                    color: searchField.text.trim().length > 0 ? Theme.onAccent : Theme.textMuted
                    font.pixelSize: Theme.fontSm
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    id: searchBtnMouse
                    anchors.fill: parent
                    enabled: searchField.text.trim().length > 0
                    hoverEnabled: true
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: root.submitSearch(searchField.text, root.defaultParamsForNewQuery())
                }
            }
        }
    }

    ColumnLayout {
        spacing: 22

        // Search Filter Chips (always include explicit "All" chip)
        Flow {
            visible: (appController.lastSearchQuery || "").length > 0 && appController.searchFilters.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 8

            Item {
                id: allFilterChip
                readonly property bool selected: (appController.lastSearchParams || "").length === 0
                implicitWidth: allChipLbl.implicitWidth + Theme.px(26)
                implicitHeight: Theme.px(30)

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radiusPill
                    color: allFilterChip.selected
                           ? Theme.accent
                           : (allChipMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface)
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                Controls.Label {
                    id: allChipLbl
                    anchors.centerIn: parent
                    text: i18n("All")
                    color: allFilterChip.selected
                           ? Theme.onAccent
                           : (allChipMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                    font.pixelSize: Theme.fontSm
                    font.weight: allFilterChip.selected ? Font.DemiBold : Font.Medium
                }

                MouseArea {
                    id: allChipMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.submitSearch(searchField.text.trim() || appController.lastSearchQuery, "")
                }
            }

            Repeater {
                model: appController.searchFilters
                delegate: Item {
                    id: filterChip
                    required property var modelData
                    readonly property bool selected: (modelData.params || "") === (appController.lastSearchParams || "")
                                                     || modelData.isSelected === true
                    implicitWidth: fLbl.implicitWidth + Theme.px(26)
                    implicitHeight: Theme.px(30)

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radiusPill
                        color: filterChip.selected
                               ? Theme.accent
                               : (fMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface)
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    }

                    Controls.Label {
                        id: fLbl
                        anchors.centerIn: parent
                        text: modelData.label || ""
                        color: filterChip.selected
                               ? Theme.onAccent
                               : (fMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                        font.pixelSize: Theme.fontSm
                        font.weight: filterChip.selected ? Font.DemiBold : Font.Medium
                    }

                    MouseArea {
                        id: fMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            const activeQuery = searchField.text.trim() || appController.lastSearchQuery
                            root.submitSearch(activeQuery, filterChip.selected ? "" : (modelData.params || ""))
                        }
                    }
                }
            }
        }

        // Recent searches when idle (before a search or after clearing)
        ColumnLayout {
            visible: !root.hasAnyResults
                     && !appController.searchLoading
                     && (appController.lastSearchQuery || "").length === 0
                     && appController.searchHistory.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Controls.Label {
                    Layout.fillWidth: true
                    text: i18n("Recent Searches")
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontHeading
                    font.weight: Font.Bold
                }
                Controls.ToolButton {
                    id: clearHistBtn
                    flat: true
                    hoverEnabled: true
                    leftPadding: Theme.px(12)
                    rightPadding: Theme.px(12)
                    topPadding: Theme.px(5)
                    bottomPadding: Theme.px(5)
                    focusPolicy: Qt.NoFocus
                    text: i18n("Clear")
                    onClicked: appController.clearSearchHistory()

                    background: Rectangle {
                        radius: Theme.radiusPill
                        color: clearHistBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }
                    }
                    contentItem: Controls.Label {
                        text: clearHistBtn.text
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                        color: clearHistBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 8
                Repeater {
                    model: appController.searchHistory
                    delegate: Item {
                        id: histChip
                        required property string modelData
                        implicitWidth: histRow.implicitWidth + Theme.px(16)
                        implicitHeight: Theme.px(32)

                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusPill
                            color: histMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }

                        MouseArea {
                            id: histMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.submitSearch(histChip.modelData, root.defaultParamsForNewQuery())
                        }

                        RowLayout {
                            id: histRow
                            anchors.centerIn: parent
                            spacing: 6

                            Kirigami.Icon {
                                source: "document-open-recent"
                                Layout.preferredWidth: Theme.px(13)
                                Layout.preferredHeight: Theme.px(13)
                                color: Theme.textMuted
                            }

                            Controls.Label {
                                text: histChip.modelData
                                color: histMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary
                                font.pixelSize: Theme.fontSm
                            }

                            Item {
                                implicitWidth: Theme.px(18)
                                implicitHeight: Theme.px(18)
                                z: 2

                                Rectangle {
                                    anchors.fill: parent
                                    radius: width / 2
                                    color: removeHistMouse.containsMouse ? Theme.hoverOverlayStrong : "transparent"
                                }

                                Kirigami.Icon {
                                    anchors.centerIn: parent
                                    width: Theme.px(11)
                                    height: Theme.px(11)
                                    source: "tab-close"
                                    color: removeHistMouse.containsMouse ? Theme.textPrimary : Theme.textMuted
                                }

                                MouseArea {
                                    id: removeHistMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: appController.removeSearchHistoryItem(histChip.modelData)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Idle hint when history is empty
        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.margins: 42
            visible: !root.hasAnyResults
                     && !appController.searchLoading
                     && (appController.lastSearchQuery || "").length === 0
                     && appController.searchHistory.length === 0
                     && appController.searchError.length === 0
            icon.name: "edit-find"
            text: i18n("Search YouTube Music")
            explanation: i18n("Press Ctrl+K anytime to jump here and search songs, albums, artists, or playlists.")
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            type: Kirigami.MessageType.Error
            visible: appController.searchError.length > 0
            text: appController.searchError
            actions: [
                Kirigami.Action {
                    text: i18n("Retry")
                    icon.name: "view-refresh"
                    onTriggered: root.submitSearch(appController.lastSearchQuery || searchField.text, appController.lastSearchParams)
                }
            ]
        }

        // Empty Search Results State
        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.margins: 42
            visible: !root.hasAnyResults
                     && !appController.searchLoading
                     && appController.searchError.length === 0
                     && (appController.lastSearchQuery || "").length > 0
            icon.name: "edit-none"
            text: i18n("No results found for \"%1\"", appController.lastSearchQuery || "")
            explanation: i18n("Try a different spelling or switch to All results.")
        }

        // Search Skeleton Loading State (lazy-instantiated only while loading)
        Loader {
            id: searchSkeletonLoader
            active: appController.searchLoading && !root.hasAnyResults
            visible: active
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28

            sourceComponent: ColumnLayout {
                width: searchSkeletonLoader.width
                spacing: 18

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 120
                    radius: 16
                    color: Theme.bgSurface
                    border.width: Theme.isOled ? 1 : 0
                    border.color: Theme.hairline

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 16
                        SkeletonBlock { Layout.preferredWidth: 88; Layout.preferredHeight: 88; radius: Theme.radiusCard }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            SkeletonBlock { Layout.preferredWidth: 110; Layout.preferredHeight: 12 }
                            SkeletonBlock { Layout.preferredWidth: 230; Layout.preferredHeight: 22 }
                            SkeletonBlock { Layout.preferredWidth: 160; Layout.preferredHeight: 13 }
                        }
                        SkeletonBlock { Layout.preferredWidth: 96; Layout.preferredHeight: 36; radius: Theme.radiusPill }
                    }
                }

                Repeater {
                    model: 6
                    delegate: RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        SkeletonBlock { Layout.preferredWidth: 26; Layout.preferredHeight: 14 }
                        SkeletonBlock { Layout.preferredWidth: 42; Layout.preferredHeight: 42; radius: Theme.radiusControl }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            SkeletonBlock { Layout.preferredWidth: 200; Layout.preferredHeight: 13 }
                            SkeletonBlock { Layout.preferredWidth: 135; Layout.preferredHeight: 11 }
                        }
                        SkeletonBlock { Layout.preferredWidth: 40; Layout.preferredHeight: 12 }
                    }
                }
            }
        }

        // Top Result Card
        Rectangle {
            id: topResultCard
            visible: appController.hasSearchTopResult
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            implicitHeight: Math.max(Theme.px(128), topResultRow.implicitHeight + 32)
            radius: 16
            color: topResultMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
            border.width: Theme.isOled ? 1 : 0
            border.color: Theme.hairline

            Behavior on color { ColorAnimation { duration: Theme.durFast } }

            MouseArea {
                id: topResultMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: appController.playShelfItem(appController.searchTopResult)
            }

            RowLayout {
                id: topResultRow
                anchors.fill: parent
                anchors.margins: 16
                spacing: 18

                Kirigami.ShadowedRectangle {
                    Layout.preferredWidth: Theme.px(96)
                    Layout.preferredHeight: Theme.px(96)
                    Layout.minimumWidth: Theme.px(96)
                    Layout.minimumHeight: Theme.px(96)
                    Layout.alignment: Qt.AlignVCenter
                    radius: appController.searchTopResult.kind === "artist" ? width / 2 : Theme.radiusCard
                    color: Theme.bgElevated
                    shadow.size: Theme.px(20)
                    shadow.yOffset: Theme.px(6)
                    shadow.color: Theme.shadowColor

                    RoundedImage {
                        anchors.fill: parent
                        radius: appController.searchTopResult.kind === "artist" ? width / 2 : Theme.radiusCard
                        maxDecodeSize: 256
                        source: appController.searchTopResult.imageSource || ""
                        fallbackIcon: appController.searchTopResult.kind === "artist" ? "view-media-artist" : "media-optical"
                        fallbackIconSize: Theme.px(30)
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: 5

                    RowLayout {
                        spacing: 6

                        Rectangle {
                            radius: Theme.radiusPill
                            color: Theme.accentSubtle
                            implicitWidth: topLbl.implicitWidth + 14
                            implicitHeight: Theme.px(20)
                            Controls.Label {
                                id: topLbl
                                anchors.centerIn: parent
                                text: i18n("TOP RESULT")
                                color: Theme.accent
                                font.pixelSize: Theme.px(10)
                                font.weight: Font.Bold
                                font.letterSpacing: 0.6
                            }
                        }

                        Rectangle {
                            radius: Theme.radiusPill
                            color: Theme.glassElevated
                            implicitWidth: kindLbl.implicitWidth + 12
                            implicitHeight: Theme.px(20)
                            Controls.Label {
                                id: kindLbl
                                anchors.centerIn: parent
                                text: root.topResultKindLabel(appController.searchTopResult.kind || "")
                                color: Theme.textSecondary
                                font.pixelSize: Theme.px(10)
                                font.weight: Font.DemiBold
                                font.letterSpacing: 0.4
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Controls.Label {
                            Layout.fillWidth: true
                            text: appController.searchTopResult.title || ""
                            color: Theme.textPrimary
                            font.pixelSize: Theme.fontHeading
                            font.weight: Font.Bold
                            elide: Text.ElideRight
                        }

                        Rectangle {
                            visible: appController.searchTopResult.isExplicit === true
                            Layout.alignment: Qt.AlignVCenter
                            radius: Theme.radiusControl
                            color: Theme.glassElevated
                            implicitWidth: topExplicitLbl.implicitWidth + 10
                            implicitHeight: topExplicitLbl.implicitHeight + 2

                            Controls.Label {
                                id: topExplicitLbl
                                anchors.centerIn: parent
                                text: "E"
                                color: Theme.textSecondary
                                font.weight: Font.Bold
                                font.pixelSize: Theme.px(10)
                            }
                        }
                    }

                    Controls.Label {
                        Layout.fillWidth: true
                        text: appController.searchTopResult.subtitle || ""
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSm
                        elide: Text.ElideRight
                    }
                }

                // Quick actions for Top Result
                RowLayout {
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 8

                    Rectangle {
                        implicitWidth: topActionRow.implicitWidth + Theme.px(24)
                        implicitHeight: Theme.px(36)
                        radius: Theme.radiusPill
                        color: topPlayMouse.containsMouse ? Theme.accentHover : Theme.accent

                        RowLayout {
                            id: topActionRow
                            anchors.centerIn: parent
                            spacing: 6
                            Kirigami.Icon {
                                source: "media-playback-start"
                                Layout.preferredWidth: Theme.iconMd
                                Layout.preferredHeight: Theme.iconMd
                                color: Theme.onAccent
                            }
                            Controls.Label {
                                text: appController.searchTopResult.kind === "track" ? i18n("Play") : i18n("Open")
                                color: Theme.onAccent
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                            }
                        }

                        MouseArea {
                            id: topPlayMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.playShelfItem(appController.searchTopResult)
                        }
                    }

                    Rectangle {
                        visible: appController.searchTopResult.kind === "track"
                                 && (appController.searchTopResult.videoId || "").length > 0
                        implicitWidth: topRadioRow.implicitWidth + Theme.px(20)
                        implicitHeight: Theme.px(36)
                        radius: Theme.radiusPill
                        color: topRadioMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface

                        RowLayout {
                            id: topRadioRow
                            anchors.centerIn: parent
                            spacing: 6
                            Kirigami.Icon {
                                source: "media-optical"
                                Layout.preferredWidth: Theme.iconMd
                                Layout.preferredHeight: Theme.iconMd
                                color: Theme.textPrimary
                            }
                            Controls.Label {
                                text: i18n("Radio")
                                color: Theme.textPrimary
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.Medium
                            }
                        }

                        MouseArea {
                            id: topRadioMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: playbackController.startRadio(
                                           appController.searchTopResult.videoId || "",
                                           appController.searchTopResult.playlistId || "")
                        }
                    }

                    Rectangle {
                        id: topPinBtn
                        readonly property bool isPlTop: appController.searchTopResult.kind === "playlist"
                                                        || ((appController.searchTopResult.browseId || "").startsWith("VL"))
                        readonly property bool topPinned: (appController.pinnedPlaylists.length >= 0)
                                                          && appController.isPlaylistPinned(appController.searchTopResult.browseId || "")
                        visible: isPlTop && !authManager.anonymousMode
                        implicitWidth: topPinRow.implicitWidth + Theme.px(20)
                        implicitHeight: Theme.px(36)
                        radius: Theme.radiusPill
                        color: topPinMouse.containsMouse ? Theme.glassElevated : Theme.glassSurface

                        RowLayout {
                            id: topPinRow
                            anchors.centerIn: parent
                            spacing: 6
                            Kirigami.Icon {
                                source: topPinBtn.topPinned ? "window-unpin" : "pin"
                                Layout.preferredWidth: Theme.iconMd
                                Layout.preferredHeight: Theme.iconMd
                                color: Theme.textPrimary
                            }
                            Controls.Label {
                                text: topPinBtn.topPinned ? i18n("Pinned") : i18n("Pin")
                                color: Theme.textPrimary
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.Medium
                            }
                        }

                        MouseArea {
                            id: topPinMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.togglePinPlaylist(appController.searchTopResult)
                        }
                    }

                    Controls.ToolButton {
                        id: topMoreBtn
                        flat: true
                        hoverEnabled: true
                        focusPolicy: Qt.NoFocus
                        implicitWidth: Theme.px(34)
                        implicitHeight: Theme.px(34)
                        onClicked: {
                            topMoreMenuLoader.active = true
                            if (topMoreMenuLoader.item) {
                                topMoreMenuLoader.item.popup(topMoreBtn, 0, topMoreBtn.height + 4)
                            }
                        }

                        background: Rectangle {
                            radius: Theme.radiusPill
                            color: topMoreBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }

                        contentItem: Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconMd
                            height: Theme.iconMd
                            source: "overflow-menu"
                            color: topMoreBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                        }

                        Controls.ToolTip.text: i18n("More options")
                        Controls.ToolTip.visible: topMoreBtn.hovered
                        Controls.ToolTip.delay: 400

                        Loader {
                            id: topMoreMenuLoader
                            active: false
                            sourceComponent: Controls.Menu {
                                readonly property var item: appController.searchTopResult
                                readonly property bool isTrack: item.kind === "track" && (item.videoId || "").length > 0

                                Controls.MenuItem {
                                    visible: isTrack
                                    height: visible ? implicitHeight : 0
                                    text: i18n("Play Next")
                                    icon.name: "media-skip-forward"
                                    onTriggered: appController.playNextFromMap(item)
                                }
                                Controls.MenuItem {
                                    visible: isTrack
                                    height: visible ? implicitHeight : 0
                                    text: i18n("Add to Queue")
                                    icon.name: "media-playlist-append"
                                    onTriggered: appController.enqueueFromMap(item)
                                }
                                Controls.MenuItem {
                                    visible: isTrack
                                    height: visible ? implicitHeight : 0
                                    text: i18n("Add to Playlist…")
                                    icon.name: "list-add"
                                    onTriggered: root.addTrackToPlaylist(item)
                                }
                                Controls.MenuItem {
                                    visible: isTrack
                                    height: visible ? implicitHeight : 0
                                    text: i18n("Switch Version…")
                                    icon.name: "view-refresh"
                                    onTriggered: root.switchVersion(item)
                                }
                                Controls.MenuItem {
                                    visible: !isTrack
                                    height: visible ? implicitHeight : 0
                                    text: i18n("Open")
                                    icon.name: "document-open"
                                    onTriggered: appController.playShelfItem(item)
                                }
                                Controls.MenuItem {
                                    text: i18n("Copy Link")
                                    icon.name: "edit-copy"
                                    onTriggered: {
                                        if (isTrack) {
                                            appController.copyTrackLink(item.videoId || "")
                                        } else {
                                            appController.copyBrowseLink(item.browseId || "", item.playlistId || "")
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Songs Section (official audio tracks prioritized)
        ColumnLayout {
            visible: appController.searchTracksModel.count > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 8

            SectionHeader {
                Layout.fillWidth: true
                title: i18n("Songs")
                badgeText: String(appController.searchTracksModel.count)
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: appController.searchTracksModel
                    delegate: TrackDelegate {
                        required property int index
                        required property var trackMap

                        Layout.fillWidth: true
                        trackIndex: index
                        trackData: trackMap
                        isActiveTrack: playbackController.hasTrack
                                       && playbackController.currentTrack.videoId === trackMap.videoId

                        onPlayRequested: function(idx) { appController.playTrackModelAt(appController.searchTracksModel, idx) }
                        onPlayNextRequested: function(t) { appController.playNextFromMap(t) }
                        onEnqueueRequested: function(t) { appController.enqueueFromMap(t) }
                        onStartRadioRequested: function(t) { playbackController.startRadio(t.videoId, t.playlistId || "") }
                        onSwitchVersionRequested: function(t) { root.switchVersion(t) }
                        onAddToPlaylistRequested: function(t) { root.addTrackToPlaylist(t) }
                        onOpenArtistRequested: function(bId) { root.openBrowse(bId, "") }
                        onOpenAlbumRequested: function(bId) { root.openBrowse(bId, "") }
                        onToggleLikeRequested: function(t) {
                            const next = t.likeStatus === "LIKE" ? "INDIFFERENT" : "LIKE"
                            appController.rateTrack(t.videoId, next)
                        }
                        onCopyLinkRequested: function(vId) { appController.copyTrackLink(vId) }
                    }
                }
            }
        }

        // Categorized Shelves (Albums -> Artists -> Playlists -> Other)
        // Uses clean wrapping grid when a category filter is active, or horizontal carousels in "All" mode
        Repeater {
            model: appController.searchShelvesModel
            delegate: Item {
                id: shelfHost
                required property string title
                required property string strapline
                required property string browseId
                required property string params
                required property bool isTrackShelf
                required property var items

                Layout.fillWidth: true
                implicitHeight: root.singleFilteredShelfMode ? gridCol.implicitHeight : carousel.implicitHeight

                ColumnLayout {
                    id: gridCol
                    visible: root.singleFilteredShelfMode
                    width: parent.width
                    spacing: 12

                    SectionHeader {
                        Layout.fillWidth: true
                        Layout.leftMargin: 28
                        Layout.rightMargin: 28
                        title: shelfHost.title
                        badgeText: String(shelfHost.items.length)
                    }

                    Flow {
                        Layout.fillWidth: true
                        Layout.leftMargin: 28
                        Layout.rightMargin: 28
                        spacing: 14

                        Repeater {
                            model: root.singleFilteredShelfMode ? shelfHost.items : []
                            delegate: MediaCard {
                                required property var modelData
                                itemData: modelData
                                onClickedItem: function(item) { appController.playShelfItem(item) }
                            }
                        }
                    }
                }

                ShelfCarousel {
                    id: carousel
                    visible: !root.singleFilteredShelfMode
                    width: parent.width
                    title: shelfHost.title
                    strapline: shelfHost.strapline
                    browseId: shelfHost.browseId
                    params: shelfHost.params
                    isTrackShelf: shelfHost.isTrackShelf
                    items: shelfHost.items
                    onOpenBrowse: function(bId, p) { root.openBrowse(bId, p) }
                    onItemActivated: function(item) { appController.playShelfItem(item) }
                    onOpenTrackContextMenu: function(item) { appController.playNextFromMap(item) }
                }
            }
        }

        // Videos Section (clean compact audio-only track list separated below Songs/Albums/Artists)
        ColumnLayout {
            visible: appController.searchVideosModel.count > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 8

            SectionHeader {
                Layout.fillWidth: true
                title: i18n("Videos")
                badgeText: String(appController.searchVideosModel.count)
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: appController.searchVideosModel
                    delegate: TrackDelegate {
                        required property int index
                        required property var trackMap

                        Layout.fillWidth: true
                        trackIndex: index
                        trackData: trackMap
                        isActiveTrack: playbackController.hasTrack
                                       && playbackController.currentTrack.videoId === trackMap.videoId

                        onPlayRequested: function(idx) { appController.playTrackModelAt(appController.searchVideosModel, idx) }
                        onPlayNextRequested: function(t) { appController.playNextFromMap(t) }
                        onEnqueueRequested: function(t) { appController.enqueueFromMap(t) }
                        onStartRadioRequested: function(t) { playbackController.startRadio(t.videoId, t.playlistId || "") }
                        onSwitchVersionRequested: function(t) { root.switchVersion(t) }
                        onAddToPlaylistRequested: function(t) { root.addTrackToPlaylist(t) }
                        onOpenArtistRequested: function(bId) { root.openBrowse(bId, "") }
                        onOpenAlbumRequested: function(bId) { root.openBrowse(bId, "") }
                        onToggleLikeRequested: function(t) {
                            const next = t.likeStatus === "LIKE" ? "INDIFFERENT" : "LIKE"
                            appController.rateTrack(t.videoId, next)
                        }
                        onCopyLinkRequested: function(vId) { appController.copyTrackLink(vId) }
                    }
                }
            }
        }

        Item {
            visible: appController.hasMoreSearch && !appController.searchLoading
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: loadMoreLbl.implicitWidth + Theme.px(32)
            implicitHeight: Theme.px(36)

            Rectangle {
                anchors.fill: parent
                radius: Theme.radiusPill
                color: loadMoreMouse.containsMouse ? Theme.glassElevated : Theme.bgSurface
                Behavior on color { ColorAnimation { duration: Theme.durFast } }
            }

            Controls.Label {
                id: loadMoreLbl
                anchors.centerIn: parent
                text: i18n("Load More Results")
                color: loadMoreMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary
                font.pixelSize: Theme.fontSm
                font.weight: Font.DemiBold
            }

            MouseArea {
                id: loadMoreMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: appController.loadMoreSearch()
            }
        }

        Controls.BusyIndicator {
            visible: appController.searchLoading && root.hasAnyResults
            running: visible && (!Window.window || Window.window.visible)
            Layout.alignment: Qt.AlignHCenter
        }
    }
}
