import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Kirigami.ScrollablePage {
    id: root

    title: appController.detailHeader.title || i18n("Details")
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0

    background: Rectangle { color: Theme.bgCanvas }

    signal openBrowse(string browseId, string params)
    signal addTrackToPlaylist(var track)
    signal switchVersion(var track)

    component HeroActionButton: Item {
        id: hBtn
        property string text: ""
        property string iconName: ""
        property bool primary: false
        property bool enabledBtn: true
        signal clicked()

        implicitWidth: hRow.implicitWidth + Theme.px(28)
        implicitHeight: Theme.px(36)
        opacity: enabledBtn ? 1.0 : 0.45

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusPill
            color: hBtn.primary
                   ? (hMouse.containsMouse && hBtn.enabledBtn ? Theme.accentHover : Theme.accent)
                   : (hMouse.containsMouse && hBtn.enabledBtn ? Theme.glassElevated : Theme.glassSurface)
            Behavior on color { ColorAnimation { duration: Theme.durFast } }
        }

        RowLayout {
            id: hRow
            anchors.centerIn: parent
            spacing: 6

            Kirigami.Icon {
                source: hBtn.iconName
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                color: hBtn.primary ? Theme.onAccent : Theme.textPrimary
                visible: hBtn.iconName.length > 0
            }

            Controls.Label {
                text: hBtn.text
                color: hBtn.primary ? Theme.onAccent : Theme.textPrimary
                font.pixelSize: Theme.fontBody
                font.weight: hBtn.primary ? Font.DemiBold : Font.Medium
            }
        }

        MouseArea {
            id: hMouse
            anchors.fill: parent
            enabled: hBtn.enabledBtn
            hoverEnabled: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: hBtn.clicked()
        }
    }

    ListView {
        id: detailList
        property int draggingIndex: -1
        property int dropTargetIndex: -1
        interactive: draggingIndex < 0
        clip: true
        topMargin: 20
        bottomMargin: 28
        spacing: 4
        cacheBuffer: 560
        model: appController.detailTracksModel

        header: Item {
            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: detailHeaderCol.implicitHeight
            height: implicitHeight

            ColumnLayout {
                id: detailHeaderCol
                width: parent.width
                spacing: 22

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    type: Kirigami.MessageType.Error
                    visible: appController.detailError.length > 0
                    text: appController.detailError
                }

                // Detail Skeleton Loading State (lazy-instantiated only while loading)
                Loader {
                    id: detailSkeletonLoader
                    active: appController.detailLoading && (appController.detailHeader.title || "").length === 0
                    visible: active
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28

                    sourceComponent: ColumnLayout {
                        width: detailSkeletonLoader.width
                        spacing: 20

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 204
                            radius: 16
                            color: Theme.bgSurface
                            border.width: Theme.isOled ? 1 : 0
                            border.color: Theme.hairline

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 22
                                spacing: 24
                                SkeletonBlock { Layout.preferredWidth: 160; Layout.preferredHeight: 160; radius: Theme.radiusArtworkLg }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 10
                                    SkeletonBlock { Layout.preferredWidth: 280; Layout.preferredHeight: 28 }
                                    SkeletonBlock { Layout.preferredWidth: 180; Layout.preferredHeight: 14 }
                                    SkeletonBlock { Layout.preferredWidth: 240; Layout.preferredHeight: 12 }
                                    RowLayout {
                                        spacing: 10
                                        SkeletonBlock { Layout.preferredWidth: 90; Layout.preferredHeight: 36; radius: Theme.radiusPill }
                                        SkeletonBlock { Layout.preferredWidth: 96; Layout.preferredHeight: 36; radius: Theme.radiusPill }
                                        SkeletonBlock { Layout.preferredWidth: 88; Layout.preferredHeight: 36; radius: Theme.radiusPill }
                                    }
                                }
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
                                    SkeletonBlock { Layout.preferredWidth: 210; Layout.preferredHeight: 13 }
                                    SkeletonBlock { Layout.preferredWidth: 140; Layout.preferredHeight: 11 }
                                }
                                SkeletonBlock { Layout.preferredWidth: 40; Layout.preferredHeight: 12 }
                            }
                        }
                    }
                }

                // Hero Detail Header Card
                Rectangle {
                    id: heroCard
                    visible: !appController.detailLoading && (appController.detailHeader.title || "").length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    Layout.bottomMargin: 18
                    implicitHeight: heroLayout.implicitHeight + 44
                    radius: 16
                    color: Theme.bgSurface
                    border.width: Theme.isOled ? 1 : 0
                    border.color: Theme.hairline

                    readonly property bool hasHeroTint: Boolean(appController.detailHeader.dominantColor)
                                                        && appController.detailHeader.dominantColor.a > 0
                    property color heroTint: hasHeroTint
                                             ? Theme.safeAccentColor(appController.detailHeader.dominantColor, Theme.isDark)
                                             : Theme.bgSurface
                    Behavior on heroTint { ColorAnimation { duration: 300; easing.type: Theme.easeStandard } }

                    Rectangle {
                        anchors.fill: parent
                        radius: heroCard.radius
                        opacity: heroCard.hasHeroTint ? 1.0 : 0.0
                        Behavior on opacity { NumberAnimation { duration: 280; easing.type: Theme.easeStandard } }
                        gradient: Gradient {
                            orientation: Gradient.Vertical
                            GradientStop {
                                position: 0.0
                                color: Theme.withAlpha(heroCard.heroTint, (Theme.isDark ? 0.20 : 0.11) * (Theme.isOled ? 0.5 : 1.0))
                            }
                            GradientStop {
                                position: 0.55
                                color: Theme.withAlpha(heroCard.heroTint, (Theme.isDark ? 0.06 : 0.03) * (Theme.isOled ? 0.5 : 1.0))
                            }
                            GradientStop { position: 1.0; color: "transparent" }
                        }
                    }

                    RowLayout {
                        id: heroLayout
                        anchors.fill: parent
                        anchors.margins: 22
                        spacing: 24

                        Kirigami.ShadowedRectangle {
                            Layout.preferredWidth: Theme.px(176)
                            Layout.preferredHeight: Theme.px(176)
                            Layout.minimumWidth: Theme.px(176)
                            Layout.minimumHeight: Theme.px(176)
                            Layout.alignment: Qt.AlignTop
                            radius: appController.detailHeader.isArtist ? width / 2 : Theme.radiusArtworkLg
                            color: Theme.bgElevated
                            shadow.size: Theme.px(32)
                            shadow.yOffset: Theme.px(10)
                            shadow.color: Theme.shadowColor

                            RoundedImage {
                                anchors.fill: parent
                                radius: appController.detailHeader.isArtist ? width / 2 : Theme.radiusArtworkLg
                                maxDecodeSize: 384
                                source: appController.detailHeader.imageSource || ""
                                fallbackIcon: appController.detailHeader.isArtist ? "view-media-artist" : "media-optical"
                                fallbackIconSize: Theme.px(42)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: appController.detailHeader.title || ""
                                    color: Theme.textPrimary
                                    font.pixelSize: Theme.fontDisplay
                                    font.weight: Font.Bold
                                    wrapMode: Text.WordWrap
                                }

                                Rectangle {
                                    visible: appController.detailHeader.isExplicit === true
                                    Layout.alignment: Qt.AlignVCenter
                                    radius: Theme.radiusControl
                                    color: Theme.glassElevated
                                    implicitWidth: detailExplicitLbl.implicitWidth + 12
                                    implicitHeight: detailExplicitLbl.implicitHeight + 4

                                    Controls.Label {
                                        id: detailExplicitLbl
                                        anchors.centerIn: parent
                                        text: "E"
                                        color: Theme.textSecondary
                                        font.weight: Font.Bold
                                        font.pixelSize: Theme.px(11)
                                    }
                                }
                            }

                            Controls.Label {
                                visible: (appController.detailHeader.subtitle || "").length > 0
                                Layout.fillWidth: true
                                text: appController.detailHeader.subtitle || ""
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontSubhead
                                wrapMode: Text.WordWrap
                            }

                            Controls.Label {
                                visible: (appController.detailHeader.secondSubtitle || "").length > 0
                                Layout.fillWidth: true
                                text: appController.detailHeader.secondSubtitle || ""
                                color: Theme.textMuted
                                font.pixelSize: Theme.fontSm
                            }

                            Controls.Label {
                                visible: (appController.detailHeader.description || "").length > 0
                                Layout.fillWidth: true
                                text: appController.detailHeader.description || ""
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontSm
                                wrapMode: Text.WordWrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                            }

                            Item { Layout.preferredHeight: 4 }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 8

                                HeroActionButton {
                                    primary: true
                                    iconName: "media-playback-start"
                                    text: i18n("Play")
                                    enabledBtn: appController.detailTracksModel.count > 0
                                                || (appController.detailHeader.playlistId || "").length > 0
                                    onClicked: appController.playDetailAll(false)
                                }

                                HeroActionButton {
                                    iconName: "media-playlist-shuffle"
                                    text: i18n("Shuffle")
                                    enabledBtn: appController.detailTracksModel.count > 0
                                    onClicked: appController.playDetailAll(true)
                                }

                                HeroActionButton {
                                    iconName: "media-optical"
                                    text: i18n("Radio")
                                    enabledBtn: (appController.detailHeader.radioPlaylistId || "").length > 0
                                                || appController.detailTracksModel.count > 0
                                    onClicked: appController.startDetailRadio()
                                }

                                HeroActionButton {
                                    visible: (appController.detailHeader.subscribeChannelId || "").length > 0
                                    iconName: appController.detailHeader.isSubscribed ? "checkmark" : "list-add"
                                    text: appController.detailHeader.isSubscribed ? i18n("Subscribed") : i18n("Subscribe")
                                    enabledBtn: authManager.signedIn
                                    onClicked: appController.toggleDetailSubscribe()
                                }

                                HeroActionButton {
                                    readonly property bool isPlaylistPage: appController.detailHeader.isPlaylist === true
                                                                         || ((appController.detailHeader.browseId || "").startsWith("VL"))
                                    readonly property bool isPinned: (appController.pinnedPlaylists.length >= 0)
                                                                     && appController.isPlaylistPinned(appController.detailHeader.browseId || "")
                                    visible: isPlaylistPage && !authManager.anonymousMode
                                    iconName: isPinned ? "window-unpin" : "pin"
                                    text: isPinned ? i18n("Pinned") : i18n("Pin to Sidebar")
                                    onClicked: appController.pinCurrentDetailPlaylist()
                                }

                                HeroActionButton {
                                    readonly property bool isPlaylistPage: appController.detailHeader.isPlaylist === true
                                                                         || ((appController.detailHeader.browseId || "").startsWith("VL"))
                                    visible: isPlaylistPage
                                             && authManager.signedIn
                                             && !authManager.anonymousMode
                                             && appController.detailHeader.isInLibrary !== true
                                             && appController.detailTracksModel.count > 0
                                    iconName: "list-add"
                                    text: i18n("Save to Library")
                                    onClicked: appController.saveDetailPlaylistToLibrary()
                                }

                                HeroActionButton {
                                    visible: appController.detailHeader.isAlbum === true && !authManager.anonymousMode
                                    readonly property bool albumSaved: (appController.savedAlbumsRevision >= 0)
                                                                       && (appController.detailHeader.isSaved === true
                                                                           || appController.isAlbumSaved(appController.detailHeader.browseId || ""))
                                    iconName: albumSaved ? "bookmark-remove" : "bookmark-new"
                                    text: albumSaved ? i18n("Saved") : i18n("Save Album")
                                    onClicked: appController.toggleSaveCurrentDetailAlbum()
                                }

                                HeroActionButton {
                                    visible: appController.detailTracksModel.count > 0
                                    iconName: "download"
                                    text: i18n("Download All")
                                    onClicked: appController.downloadDetailAll()
                                }

                                HeroActionButton {
                                    visible: appController.detailHeader.isEditable === true && authManager.signedIn
                                    iconName: "edit-rename"
                                    text: i18n("Rename")
                                    onClicked: renameDialog.open()
                                }

                                HeroActionButton {
                                    visible: appController.detailHeader.isEditable === true && authManager.signedIn
                                    iconName: "edit-delete"
                                    text: i18n("Delete")
                                    onClicked: {
                                        appController.deletePlaylist(appController.detailHeader.playlistId)
                                        applicationWindow().pageStack.pop()
                                    }
                                }
                            }
                        }
                    }
                }

                // Inline In-Playlist / Album Filter & Sort Toolbar
                RowLayout {
                    visible: appController.detailTracksModel.totalCount > 0 && !appController.detailLoading
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    Layout.bottomMargin: 8
                    spacing: 10

                    Controls.TextField {
                        id: detailFilterField
                        Layout.fillWidth: true
                        Layout.maximumWidth: Theme.px(320)
                        Layout.preferredHeight: Theme.px(34)
                        placeholderText: i18n("Filter tracks…")
                        onTextChanged: {
                            if (appController.detailTracksModel.filterText !== text) {
                                appController.detailTracksModel.filterText = text
                            }
                        }
                        Connections {
                            target: appController.detailTracksModel
                            function onFilterSortChanged() {
                                if (detailFilterField.text !== appController.detailTracksModel.filterText) {
                                    detailFilterField.text = appController.detailTracksModel.filterText
                                }
                            }
                        }
                    }

                    Controls.ToolButton {
                        id: clearDetailFilterBtn
                        flat: true
                        hoverEnabled: true
                        focusPolicy: Qt.NoFocus
                        visible: detailFilterField.text.length > 0
                        implicitWidth: Theme.px(28)
                        implicitHeight: Theme.px(28)
                        onClicked: {
                            detailFilterField.clear()
                            appController.detailTracksModel.filterText = ""
                        }

                        background: Rectangle {
                            radius: Theme.radiusPill
                            color: clearDetailFilterBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                        }
                        contentItem: Kirigami.Icon {
                            anchors.centerIn: parent
                            width: Theme.iconSm
                            height: Theme.iconSm
                            source: "edit-clear"
                            color: Theme.textSecondary
                        }
                    }

                    Controls.ComboBox {
                        id: detailSortCombo
                        Layout.preferredWidth: Theme.px(165)
                        Layout.preferredHeight: Theme.px(34)
                        model: [
                            i18n("Sort: Default"),
                            i18n("Sort: Title A–Z"),
                            i18n("Sort: Artist A–Z"),
                            i18n("Sort: Duration"),
                            i18n("Sort: Reverse"),
                            i18n("Sort: Shuffled")
                        ]
                        currentIndex: appController.detailTracksModel.sortMode
                        onActivated: function(idx) { appController.detailTracksModel.sortMode = idx }
                    }

                    Controls.Label {
                        visible: appController.detailTracksModel.totalCount > 0
                        text: appController.detailTracksModel.count === appController.detailTracksModel.totalCount
                              ? i18np("%1 track", "%1 tracks", appController.detailTracksModel.totalCount)
                              : i18n("%1 of %2", appController.detailTracksModel.count, appController.detailTracksModel.totalCount)
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSm
                    }

                    Item { Layout.fillWidth: true }

                    Controls.Label {
                        visible: appController.detailHeader.isEditable === true
                                 && !appController.detailTracksModel.isFilteredOrSorted
                                 && appController.detailTracksModel.totalCount > 1
                        text: i18n("Drag ⋮⋮ to reorder")
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontXs
                    }
                }
            }
        }

        delegate: Item {
            required property int index
            required property var trackMap

            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: detailTrackDel.implicitHeight
            height: implicitHeight

            TrackDelegate {
                id: detailTrackDel
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 28
                anchors.rightMargin: 28
                trackIndex: parent.index
                trackData: parent.trackMap
                showRemoveFromPlaylist: appController.detailHeader.isEditable === true
                showDragHandle: appController.detailHeader.isEditable === true
                                && !appController.detailTracksModel.isFilteredOrSorted
                                && appController.detailTracksModel.count > 1
                dragSourceIndex: detailList.draggingIndex
                dragTargetIndex: detailList.dropTargetIndex
                isActiveTrack: playbackController.hasTrack
                               && playbackController.currentTrack.videoId === parent.trackMap.videoId

                onPlayRequested: function(idx) {
                    appController.playTrackModelAt(appController.detailTracksModel, idx,
                                                   appController.detailHeader.playlistId || "")
                }
                onPlayNextRequested: function(t) { appController.playNextFromMap(t) }
                onEnqueueRequested: function(t) { appController.enqueueFromMap(t) }
                onStartRadioRequested: function(t) { playbackController.startRadio(t.videoId, t.playlistId || "") }
                onSwitchVersionRequested: function(t) { root.switchVersion(t) }
                onAddToPlaylistRequested: function(t) { root.addTrackToPlaylist(t) }
                onRemoveFromPlaylistRequested: function(idx) { appController.removeTrackFromDetailPlaylist(idx) }
                onOpenArtistRequested: function(bId) { root.openBrowse(bId, "") }
                onOpenAlbumRequested: function(bId) { root.openBrowse(bId, "") }
                onToggleLikeRequested: function(t) {
                    const next = t.likeStatus === "LIKE" ? "INDIFFERENT" : "LIKE"
                    appController.rateTrack(t.videoId, next)
                }
                onCopyLinkRequested: function(vId) { appController.copyTrackLink(vId) }
                onDragHandlePressed: function(idx) {
                    detailList.draggingIndex = idx
                    detailList.dropTargetIndex = idx
                }
                onDragHandleMoved: function(contentYPos) {
                    if (detailList.draggingIndex < 0) return
                    const clampedY = Math.max(0, Math.min(detailList.contentHeight - 1, contentYPos))
                    const target = detailList.indexAt(10, clampedY)
                    if (target >= 0) {
                        detailList.dropTargetIndex = target
                    }
                }
                onDragHandleReleased: {
                    const from = detailList.draggingIndex
                    const to = detailList.dropTargetIndex
                    detailList.draggingIndex = -1
                    detailList.dropTargetIndex = -1
                    if (from >= 0 && to >= 0 && from !== to) {
                        appController.moveTrackInDetailPlaylist(from, to)
                    }
                }
                onDragHandleCanceled: {
                    detailList.draggingIndex = -1
                    detailList.dropTargetIndex = -1
                }
            }
        }

        footer: Item {
            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: detailFooterCol.implicitHeight
            height: implicitHeight

            ColumnLayout {
                id: detailFooterCol
                width: parent.width
                spacing: 22

                Item {
                    Layout.preferredHeight: (appController.detailShelvesModel.count > 0
                                             || appController.hasMoreDetail
                                             || appController.detailLoading) ? 18 : 0
                }

                // Sub-shelves (artist albums, singles, related artists, etc.)
                Repeater {
                    model: appController.detailShelvesModel
                    delegate: ShelfCarousel {
                        Layout.fillWidth: true
                        onOpenBrowse: function(bId, p) { root.openBrowse(bId, p) }
                        onItemActivated: function(item) { appController.playShelfItem(item) }
                        onOpenTrackContextMenu: function(item) { appController.playNextFromMap(item) }
                    }
                }

                Controls.Button {
                    visible: appController.hasMoreDetail && !appController.detailLoading
                    Layout.alignment: Qt.AlignHCenter
                    text: i18n("Load More")
                    onClicked: appController.loadMoreDetail()
                }

                Controls.BusyIndicator {
                    visible: appController.detailLoading && (appController.detailHeader.title || "").length > 0
                    running: visible && (!Window.window || Window.window.visible)
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }
    }

    Kirigami.Dialog {
        id: renameDialog
        title: i18n("Rename Playlist")
        preferredWidth: 380
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel

        customFooterActions: [
            Kirigami.Action {
                text: i18n("Save")
                icon.name: "dialog-ok-apply"
                enabled: renameField.text.trim().length > 0
                onTriggered: {
                    appController.renamePlaylist(appController.detailHeader.playlistId, renameField.text)
                    renameDialog.close()
                }
            }
        ]

        Controls.TextField {
            id: renameField
            Layout.fillWidth: true
            text: appController.detailHeader.title || ""
        }
    }
}
