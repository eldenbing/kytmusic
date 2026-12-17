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
    topPadding: 16
    bottomPadding: 24

    background: Rectangle { color: Theme.bgCanvas }

    signal openBrowse(string browseId, string params)
    signal addTrackToPlaylist(var track)
    signal switchVersion(var track)

    property bool suggestionsOpen: false
    property int highlightedSuggestionIndex: -1
    property bool suppressNextSuggest: false

    function focusSearchInput() {
        searchField.forceActiveFocus()
        if (searchField.text.length > 0) {
            searchField.selectAll()
        }
    }

    function submitSearch(q, params) {
        const clean = (q || "").trim()
        if (clean.length === 0) {
            return
        }
        suggestDebounce.stop()
        root.suggestionsOpen = false
        root.highlightedSuggestionIndex = -1
        suggestionsPopup.close()
        appController.clearSearchSuggestions()
        root.suppressNextSuggest = true
        searchField.text = clean
        root.suppressNextSuggest = false
        appController.performSearch(clean, params || "")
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

    Component.onCompleted: {
        if ((appController.lastSearchQuery || "").length > 0) {
            root.suppressNextSuggest = true
            searchField.text = appController.lastSearchQuery
            root.suppressNextSuggest = false
        }
        Qt.callLater(root.focusSearchInput)
    }

    Timer {
        id: suggestDebounce
        interval: 220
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
                    if (suggestionsPopup.opened) {
                        root.suggestionsOpen = false
                        root.highlightedSuggestionIndex = -1
                        suggestionsPopup.close()
                        event.accepted = true
                    }
                }
                onAccepted: {
                    if (suggestionsPopup.opened
                            && root.highlightedSuggestionIndex >= 0
                            && root.highlightedSuggestionIndex < appController.searchSuggestions.length) {
                        const chosen = appController.searchSuggestions[root.highlightedSuggestionIndex]
                        root.submitSearch(chosen.query || text, "")
                    } else {
                        root.submitSearch(text, "")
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
                                            source: "edit-find"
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
                                        onClicked: root.submitSearch(sugRow.modelData.query || sugRow.modelData.displayText || "", "")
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
                    onClicked: root.submitSearch(searchField.text, "")
                }
            }
        }
    }

    ColumnLayout {
        spacing: 22

        // Search Filter Chips (with explicit "All" chip)
        Flow {
            visible: appController.searchFilters.length > 0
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
                    onClicked: root.submitSearch(searchField.text, "")
                }
            }

            Repeater {
                model: appController.searchFilters
                delegate: Item {
                    id: filterChip
                    required property var modelData
                    readonly property bool selected: modelData.isSelected === true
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
                        onClicked: root.submitSearch(searchField.text, filterChip.selected ? "" : (modelData.params || ""))
                    }
                }
            }
        }

        // Recent searches when idle
        ColumnLayout {
            visible: appController.searchTracksModel.count === 0
                     && appController.searchShelvesModel.count === 0
                     && !appController.hasSearchTopResult
                     && !appController.searchLoading
                     && appController.searchHistory.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 10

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
                        required property string modelData
                        implicitWidth: histLbl.implicitWidth + 24
                        implicitHeight: 30

                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusPill
                            color: histMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }

                        Controls.Label {
                            id: histLbl
                            anchors.centerIn: parent
                            text: modelData
                            color: histMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary
                            font.pixelSize: Theme.fontSm
                        }

                        MouseArea {
                            id: histMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.submitSearch(modelData, "")
                        }
                    }
                }
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            type: Kirigami.MessageType.Error
            visible: appController.searchError.length > 0
            text: appController.searchError
        }

        // Search Skeleton Loading State (lazy-instantiated only while loading)
        Loader {
            id: searchSkeletonLoader
            active: appController.searchLoading
                    && appController.searchTracksModel.count === 0
                    && appController.searchShelvesModel.count === 0
                    && !appController.hasSearchTopResult
            visible: active
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28

            sourceComponent: ColumnLayout {
                width: searchSkeletonLoader.width
                spacing: 18

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 112
                    radius: 16
                    color: Theme.bgSurface
                    border.width: Theme.isOled ? 1 : 0
                    border.color: Theme.hairline

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 16
                        SkeletonBlock { Layout.preferredWidth: 84; Layout.preferredHeight: 84; radius: Theme.radiusCard }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            SkeletonBlock { Layout.preferredWidth: 80; Layout.preferredHeight: 11 }
                            SkeletonBlock { Layout.preferredWidth: 220; Layout.preferredHeight: 20 }
                            SkeletonBlock { Layout.preferredWidth: 150; Layout.preferredHeight: 13 }
                        }
                        SkeletonBlock { Layout.preferredWidth: 92; Layout.preferredHeight: 34; radius: Theme.radiusPill }
                    }
                }

                Repeater {
                    model: 5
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
            implicitHeight: Theme.px(122)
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
                anchors.fill: parent
                anchors.margins: 16
                spacing: 18

                Kirigami.ShadowedRectangle {
                    Layout.preferredWidth: Theme.px(88)
                    Layout.preferredHeight: Theme.px(88)
                    Layout.minimumWidth: Theme.px(88)
                    Layout.minimumHeight: Theme.px(88)
                    Layout.alignment: Qt.AlignVCenter
                    radius: appController.searchTopResult.kind === "artist" ? width / 2 : Theme.radiusCard
                    color: Theme.bgElevated
                    shadow.size: Theme.px(20)
                    shadow.yOffset: Theme.px(6)
                    shadow.color: Theme.shadowColor

                    RoundedImage {
                        anchors.fill: parent
                        radius: appController.searchTopResult.kind === "artist" ? width / 2 : Theme.radiusCard
                        maxDecodeSize: 192
                        source: appController.searchTopResult.imageSource || ""
                        fallbackIcon: appController.searchTopResult.kind === "artist" ? "view-media-artist" : "media-optical"
                        fallbackIconSize: Theme.px(28)
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Rectangle {
                        radius: Theme.radiusPill
                        color: Theme.accentSubtle
                        implicitWidth: topLbl.implicitWidth + 14
                        implicitHeight: 20
                        Controls.Label {
                            id: topLbl
                            anchors.centerIn: parent
                            text: i18n("TOP RESULT")
                            color: Theme.accent
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            font.letterSpacing: 0.6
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

                Rectangle {
                    implicitWidth: topActionRow.implicitWidth + 24
                    implicitHeight: 36
                    radius: Theme.radiusPill
                    color: topPlayMouse.containsMouse ? Theme.accentHover : Theme.accent

                    RowLayout {
                        id: topActionRow
                        anchors.centerIn: parent
                        spacing: 6
                        Kirigami.Icon {
                            source: "media-playback-start"
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16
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
            }
        }

        // Categorized Track Results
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

        // Categorized Shelves (Albums, Artists, Playlists)
        Repeater {
            model: appController.searchShelvesModel
            delegate: ShelfCarousel {
                Layout.fillWidth: true
                onOpenBrowse: function(bId, p) { root.openBrowse(bId, p) }
                onItemActivated: function(item) { appController.playShelfItem(item) }
                onOpenTrackContextMenu: function(item) { appController.playNextFromMap(item) }
            }
        }

        Controls.Button {
            visible: appController.hasMoreSearch && !appController.searchLoading
            Layout.alignment: Qt.AlignHCenter
            text: i18n("Load More Results")
            onClicked: appController.loadMoreSearch()
        }

        Controls.BusyIndicator {
            visible: appController.searchLoading
                     && (appController.searchTracksModel.count > 0 || appController.searchShelvesModel.count > 0)
            running: visible && (!Window.window || Window.window.visible)
            Layout.alignment: Qt.AlignHCenter
        }
    }
}
