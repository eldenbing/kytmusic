import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Kirigami.ScrollablePage {
    id: root

    readonly property string sectionTitle: {
        switch (appController.activeLibraryTab) {
        case 0: return i18n("Liked Songs")
        case 1: return i18n("Playlists")
        case 2: return i18n("Albums")
        case 3: return i18n("Artists")
        case 4: return i18n("History")
        case 5: return i18n("Uploads")
        case 6: return i18n("Downloads")
        default: return i18n("Library")
        }
    }

    title: root.sectionTitle
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0

    background: Rectangle { color: Theme.bgCanvas }

    signal openBrowse(string browseId, string params)
    signal openAuthDialog()
    signal openLikedTriage()
    signal addTrackToPlaylist(var track)
    signal switchVersion(var track)

    property string albumFilterText: ""
    property int albumSortMode: 0 // 0=Recently Saved, 1=Title A-Z, 2=Artist A-Z, 3=Year
    property string artistFilterText: ""
    property bool artistSubscribedOnly: false
    property int artistSortMode: 0 // 0=Default, 1=Name A-Z

    readonly property var filteredSortedArtists: {
        const src = appController.libraryArtists || []
        const needle = root.artistFilterText.trim().toLowerCase()
        const out = []
        for (let i = 0; i < src.length; ++i) {
            const a = src[i]
            if (root.artistSubscribedOnly && a.isSubscribed !== true) {
                continue
            }
            if (needle.length > 0) {
                const t = (a.title || "").toLowerCase()
                const sub = (a.subtitle || "").toLowerCase()
                if (!t.includes(needle) && !sub.includes(needle)) {
                    continue
                }
            }
            out.push(a)
        }
        if (root.artistSortMode === 1) {
            out.sort(function(a, b) {
                return (a.title || "").localeCompare(b.title || "")
            })
        }
        return out
    }

    readonly property var filteredSortedAlbums: {
        const src = appController.libraryAlbums || []
        const needle = root.albumFilterText.trim().toLowerCase()
        const out = []
        for (let i = 0; i < src.length; ++i) {
            const a = src[i]
            if (needle.length > 0) {
                const t = (a.title || "").toLowerCase()
                const ar = (a.artist || "").toLowerCase()
                const sub = (a.subtitle || "").toLowerCase()
                if (!t.includes(needle) && !ar.includes(needle) && !sub.includes(needle)) {
                    continue
                }
            }
            out.push(a)
        }
        if (root.albumSortMode === 1) {
            out.sort(function(a, b) {
                return (a.title || "").localeCompare(b.title || "")
            })
        } else if (root.albumSortMode === 2) {
            out.sort(function(a, b) {
                return (a.artist || a.subtitle || "").localeCompare(b.artist || b.subtitle || "")
            })
        } else if (root.albumSortMode === 3) {
            out.sort(function(a, b) {
                const ya = parseInt(a.year || "0", 10) || 0
                const yb = parseInt(b.year || "0", 10) || 0
                return yb - ya
            })
        }
        return out
    }

    function openCreatePlaylistDialog() {
        createPlaylistDialog.open()
    }

    actions: [
        Kirigami.Action {
            text: i18n("New Playlist")
            icon.name: "list-add"
            enabled: authManager.signedIn
            onTriggered: createPlaylistDialog.open()
        },
        Kirigami.Action {
            text: i18n("Refresh")
            icon.name: "view-refresh"
            onTriggered: appController.loadLibraryTab(appController.activeLibraryTab)
        }
    ]

    ListView {
        id: libraryList
        clip: true
        topMargin: 16
        bottomMargin: 24
        spacing: 4
        cacheBuffer: 560
        model: appController.libraryTracksModel

        header: Item {
            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: libHeaderCol.implicitHeight
            height: implicitHeight

            ColumnLayout {
                id: libHeaderCol
                width: parent.width
                spacing: 20

                Kirigami.PlaceholderMessage {
                    Layout.fillWidth: true
                    Layout.margins: 48
                    visible: authManager.anonymousMode && appController.activeLibraryTab !== 6
                    icon.name: "view-private"
                    text: i18n("Anonymous Mode Active")
                    explanation: i18n("Your library and listening history are hidden and won't be saved while browsing anonymously.")
                    helpfulAction: Kirigami.Action {
                        text: authManager.hasSavedAccounts
                              ? i18n("Swap back to %1", authManager.savedAccountLabel)
                              : i18n("Exit Anonymous Mode")
                        icon.name: "system-switch-user"
                        onTriggered: authManager.setAnonymousMode(false)
                    }
                }

                Kirigami.PlaceholderMessage {
                    Layout.fillWidth: true
                    Layout.margins: 48
                    visible: !authManager.anonymousMode
                             && !authManager.signedIn
                             && appController.activeLibraryTab !== 4
                             && appController.activeLibraryTab !== 6
                             && !(appController.activeLibraryTab === 2 && appController.libraryAlbums.length > 0)
                    icon.name: "user-identity"
                    text: i18n("Sign in to view your %1", root.sectionTitle)
                    explanation: i18n("Liked songs, playlists, saved albums, subscriptions, and uploads require an authenticated YouTube Music session.")
                    helpfulAction: Kirigami.Action {
                        text: i18n("Sign in…")
                        icon.name: "dialog-password"
                        onTriggered: root.openAuthDialog()
                    }
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    type: Kirigami.MessageType.Error
                    visible: appController.libraryError.length > 0
                    text: appController.libraryError
                }

                // Skeleton loading placeholders (lazy-instantiated only while loading)
                Loader {
                    id: libSkeletonLoader
                    active: appController.libraryLoading
                            && appController.libraryTracksModel.count === 0
                            && appController.libraryShelvesModel.count === 0
                            && !(appController.activeLibraryTab === 2 && appController.libraryAlbums.length > 0)
                            && !(appController.activeLibraryTab === 3 && appController.libraryArtists.length > 0)
                    visible: active
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28

                    sourceComponent: ColumnLayout {
                        width: libSkeletonLoader.width
                        spacing: 10

                        // Track list skeleton
                        Repeater {
                            model: (appController.activeLibraryTab === 0 || appController.activeLibraryTab === 4 || appController.activeLibraryTab === 5) ? 8 : 0
                            delegate: RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                SkeletonBlock { Layout.preferredWidth: 26; Layout.preferredHeight: 14 }
                                SkeletonBlock { Layout.preferredWidth: 42; Layout.preferredHeight: 42; radius: Theme.radiusControl }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    SkeletonBlock { Layout.preferredWidth: 220; Layout.preferredHeight: 13 }
                                    SkeletonBlock { Layout.preferredWidth: 150; Layout.preferredHeight: 11 }
                                }
                                SkeletonBlock { Layout.preferredWidth: 40; Layout.preferredHeight: 12 }
                            }
                        }

                        // Card grid/shelf skeleton
                        Repeater {
                            model: (appController.activeLibraryTab >= 1 && appController.activeLibraryTab <= 3) ? 2 : 0
                            delegate: ColumnLayout {
                                Layout.fillWidth: true
                                Layout.bottomMargin: 16
                                spacing: 14
                                SkeletonBlock { Layout.preferredWidth: 170; Layout.preferredHeight: 22 }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    clip: true
                                    Repeater {
                                        model: 6
                                        delegate: ColumnLayout {
                                            Layout.preferredWidth: 168
                                            Layout.minimumWidth: 168
                                            spacing: 8
                                            SkeletonBlock {
                                                Layout.preferredWidth: 168
                                                Layout.preferredHeight: 168
                                                radius: appController.activeLibraryTab === 3 ? 84 : Theme.radiusCard
                                            }
                                            SkeletonBlock { Layout.preferredWidth: 130; Layout.preferredHeight: 13 }
                                            SkeletonBlock { Layout.preferredWidth: 88; Layout.preferredHeight: 11 }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Responsive Albums Grid Tab (tabIndex === 2)
                ColumnLayout {
                    visible: appController.activeLibraryTab === 2 && !authManager.anonymousMode
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    spacing: 16

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        visible: appController.libraryAlbums.length > 0 || root.albumFilterText.length > 0

                        Controls.TextField {
                            id: albumFilterField
                            Layout.fillWidth: true
                            Layout.maximumWidth: Theme.px(340)
                            Layout.preferredHeight: Theme.px(36)
                            placeholderText: i18n("Filter albums by title or artist…")
                            text: root.albumFilterText
                            onTextChanged: root.albumFilterText = text
                        }

                        Controls.ToolButton {
                            id: clearAlbumFilterBtn
                            flat: true
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            visible: albumFilterField.text.length > 0
                            implicitWidth: Theme.px(28)
                            implicitHeight: Theme.px(28)
                            onClicked: {
                                albumFilterField.clear()
                                root.albumFilterText = ""
                            }
                            background: Rectangle {
                                radius: Theme.radiusPill
                                color: clearAlbumFilterBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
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
                            Layout.preferredWidth: Theme.px(175)
                            Layout.preferredHeight: Theme.px(36)
                            model: [
                                i18n("Sort: Recently Saved"),
                                i18n("Sort: Title A–Z"),
                                i18n("Sort: Artist A–Z"),
                                i18n("Sort: Year")
                            ]
                            currentIndex: root.albumSortMode
                            onActivated: function(idx) { root.albumSortMode = idx }
                        }

                        Controls.Label {
                            text: i18np("%1 album", "%1 albums", root.filteredSortedAlbums.length)
                            color: Theme.textMuted
                            font.pixelSize: Theme.fontSm
                        }

                        Item { Layout.fillWidth: true }
                    }

                    Kirigami.PlaceholderMessage {
                        Layout.fillWidth: true
                        Layout.margins: 36
                        visible: !appController.libraryLoading && root.filteredSortedAlbums.length === 0
                                 && (authManager.signedIn || appController.libraryAlbums.length > 0)
                        icon.name: "media-album-cover"
                        text: root.albumFilterText.trim().length > 0
                              ? i18n("No matching albums")
                              : i18n("No saved albums yet")
                        explanation: root.albumFilterText.trim().length > 0
                                     ? i18n("Try clearing your filter query.")
                                     : i18n("Open any album and click Save Album to keep it here.")
                    }

                    Flow {
                        visible: root.filteredSortedAlbums.length > 0
                        Layout.fillWidth: true
                        spacing: 16

                        Repeater {
                            model: appController.activeLibraryTab === 2 ? root.filteredSortedAlbums : []
                            delegate: Item {
                                id: albumCard
                                required property var modelData
                                width: Theme.cardWidth
                                height: Theme.cardHeight + Theme.px(14)

                                readonly property bool hovered: albumHover.hovered

                                HoverHandler { id: albumHover }

                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: function(mouse) {
                                        if (mouse.button === Qt.RightButton) {
                                            albumCtxLoader.active = true
                                            if (albumCtxLoader.item) {
                                                albumCtxLoader.item.popup()
                                            }
                                        } else {
                                            root.openBrowse(albumCard.modelData.browseId || "", "")
                                        }
                                    }
                                }

                                Loader {
                                    id: albumCtxLoader
                                    active: false
                                    sourceComponent: Controls.Menu {
                                        Controls.MenuItem {
                                            text: i18n("Open Album")
                                            icon.name: "media-album-cover"
                                            onTriggered: root.openBrowse(albumCard.modelData.browseId || "", "")
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Play")
                                            icon.name: "media-playback-start"
                                            onTriggered: appController.playAlbumFromCard(albumCard.modelData, false, false)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Shuffle")
                                            icon.name: "media-playlist-shuffle"
                                            onTriggered: appController.playAlbumFromCard(albumCard.modelData, true, false)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Play Next")
                                            icon.name: "media-seek-forward"
                                            onTriggered: appController.playAlbumFromCard(albumCard.modelData, false, true)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Start Radio")
                                            icon.name: "media-optical"
                                            onTriggered: appController.startAlbumRadioFromCard(albumCard.modelData)
                                        }
                                        Controls.MenuSeparator {}
                                        Controls.MenuItem {
                                            text: i18n("Remove from Albums")
                                            icon.name: "bookmark-remove"
                                            onTriggered: appController.toggleSaveAlbum(albumCard.modelData)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Copy Link")
                                            icon.name: "edit-copy"
                                            onTriggered: appController.copyBrowseLink(albumCard.modelData.browseId || "",
                                                                                      albumCard.modelData.playlistId || "")
                                        }
                                    }
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    spacing: 8

                                    Item {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: width
                                        Layout.minimumHeight: width

                                        Kirigami.ShadowedRectangle {
                                            anchors.fill: parent
                                            radius: Theme.radiusCard
                                            color: Theme.bgCard
                                            shadow.size: albumCard.hovered ? Theme.px(22) : Theme.px(12)
                                            shadow.yOffset: albumCard.hovered ? Theme.px(8) : Theme.px(4)
                                            shadow.color: Theme.shadowColor

                                            RoundedImage {
                                                anchors.fill: parent
                                                source: albumCard.modelData.imageSource || ""
                                                radius: Theme.radiusCard
                                                maxDecodeSize: 256
                                                hoverZoom: true
                                                forceZoom: albumCard.hovered
                                                placeholderColor: Theme.bgSurface
                                                fallbackIcon: "media-album-cover"
                                                fallbackIconSize: 38
                                            }

                                            Rectangle {
                                                anchors.left: parent.left
                                                anchors.right: parent.right
                                                anchors.bottom: parent.bottom
                                                height: 68
                                                radius: Theme.radiusCard
                                                opacity: albumCard.hovered ? 0.65 : 0.0
                                                Behavior on opacity { NumberAnimation { duration: Theme.durFast } }
                                                gradient: Gradient {
                                                    GradientStop { position: 0.0; color: "transparent" }
                                                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.85) }
                                                }
                                            }

                                            // Direct Play Button on Hover
                                            Kirigami.ShadowedRectangle {
                                                anchors.right: parent.right
                                                anchors.bottom: parent.bottom
                                                anchors.margins: 10
                                                width: Theme.px(38)
                                                height: Theme.px(38)
                                                radius: width / 2
                                                color: albumPlayMouse.containsMouse ? Theme.accentHover : Theme.accent
                                                shadow.size: Theme.px(12)
                                                shadow.yOffset: Theme.px(3)
                                                shadow.color: Theme.shadowColor
                                                opacity: albumCard.hovered ? 0.98 : 0.0
                                                scale: albumCard.hovered ? 1.0 : 0.82
                                                z: 2
                                                Behavior on opacity { NumberAnimation { duration: Theme.durFast } }
                                                Behavior on scale { NumberAnimation { duration: Theme.durFast } }

                                                Kirigami.Icon {
                                                    anchors.centerIn: parent
                                                    width: Theme.iconLg
                                                    height: Theme.iconLg
                                                    source: "media-playback-start"
                                                    color: Theme.onAccent
                                                }

                                                MouseArea {
                                                    id: albumPlayMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: appController.playAlbumFromCard(albumCard.modelData, false, false)
                                                }
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 5

                                            Controls.Label {
                                                Layout.fillWidth: true
                                                text: albumCard.modelData.title || ""
                                                color: Theme.textPrimary
                                                font.pixelSize: Theme.fontBody
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }

                                            Rectangle {
                                                visible: albumCard.modelData.isExplicit === true
                                                Layout.alignment: Qt.AlignVCenter
                                                radius: Theme.radiusControl
                                                color: Theme.glassElevated
                                                implicitWidth: albExpLbl.implicitWidth + 8
                                                implicitHeight: albExpLbl.implicitHeight + 2

                                                Controls.Label {
                                                    id: albExpLbl
                                                    anchors.centerIn: parent
                                                    text: "E"
                                                    color: Theme.textSecondary
                                                    font.weight: Font.Bold
                                                    font.pixelSize: Theme.px(10)
                                                }
                                            }
                                        }

                                        Controls.Label {
                                            readonly property bool clickableArtist: (albumCard.modelData.artistBrowseId || "").length > 0
                                            Layout.fillWidth: true
                                            text: {
                                                const ar = albumCard.modelData.artist || albumCard.modelData.subtitle || ""
                                                const yr = albumCard.modelData.year || ""
                                                if (ar.length > 0 && yr.length > 0 && !ar.includes(yr)) {
                                                    return ar + " • " + yr
                                                }
                                                return ar.length > 0 ? ar : yr
                                            }
                                            color: (clickableArtist && artistLinkMouse.containsMouse) ? Theme.accent : Theme.textSecondary
                                            font.pixelSize: Theme.fontSm
                                            font.underline: clickableArtist && artistLinkMouse.containsMouse
                                            elide: Text.ElideRight

                                            MouseArea {
                                                id: artistLinkMouse
                                                anchors.fill: parent
                                                enabled: parent.clickableArtist
                                                hoverEnabled: parent.clickableArtist
                                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                                onClicked: root.openBrowse(albumCard.modelData.artistBrowseId || "", "")
                                            }
                                        }
                                    }

                                    Item { Layout.fillHeight: true }
                                }
                            }
                        }
                    }
                }

                // Responsive Artists Grid Tab (tabIndex === 3)
                ColumnLayout {
                    visible: appController.activeLibraryTab === 3 && !authManager.anonymousMode
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    spacing: 16

                    Flow {
                        Layout.fillWidth: true
                        spacing: 10
                        visible: appController.libraryArtists.length > 0 || root.artistFilterText.length > 0

                        Controls.TextField {
                            id: artistFilterField
                            width: Theme.px(280)
                            height: Theme.px(36)
                            placeholderText: i18n("Filter artists…")
                            text: root.artistFilterText
                            onTextChanged: root.artistFilterText = text
                        }

                        Controls.Button {
                            text: i18n("All")
                            checkable: true
                            checked: !root.artistSubscribedOnly
                            onClicked: root.artistSubscribedOnly = false
                        }

                        Controls.Button {
                            text: i18n("Subscribed")
                            checkable: true
                            checked: root.artistSubscribedOnly
                            onClicked: root.artistSubscribedOnly = true
                        }

                        Controls.ComboBox {
                            width: Theme.px(160)
                            height: Theme.px(36)
                            model: [i18n("Sort: Default"), i18n("Sort: Name A–Z")]
                            currentIndex: root.artistSortMode
                            onActivated: function(idx) { root.artistSortMode = idx }
                        }

                        Controls.Label {
                            height: Theme.px(36)
                            verticalAlignment: Text.AlignVCenter
                            text: i18np("%1 artist", "%1 artists", root.filteredSortedArtists.length)
                            color: Theme.textMuted
                            font.pixelSize: Theme.fontSm
                        }
                    }

                    Kirigami.PlaceholderMessage {
                        Layout.fillWidth: true
                        Layout.margins: 36
                        visible: !appController.libraryLoading && root.filteredSortedArtists.length === 0
                                 && authManager.signedIn
                        icon.name: "view-media-artist"
                        text: root.artistFilterText.trim().length > 0 || root.artistSubscribedOnly
                              ? i18n("No matching artists")
                              : i18n("No followed or library artists yet")
                        explanation: root.artistFilterText.trim().length > 0 || root.artistSubscribedOnly
                                     ? i18n("Try clearing your filter or switching back to All.")
                                     : i18n("Follow artists or save their songs to see them here.")
                    }

                    Flow {
                        visible: root.filteredSortedArtists.length > 0
                        Layout.fillWidth: true
                        spacing: 16

                        Repeater {
                            model: appController.activeLibraryTab === 3 ? root.filteredSortedArtists : []
                            delegate: Item {
                                id: artistCard
                                required property var modelData
                                width: Theme.cardWidth
                                height: Theme.cardWidth + Theme.px(52)

                                readonly property bool hovered: artistHover.hovered
                                readonly property bool isFollowed: artistCard.modelData.isSubscribed === true

                                HoverHandler { id: artistHover }

                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: function(mouse) {
                                        if (mouse.button === Qt.RightButton) {
                                            artistCtxLoader.active = true
                                            if (artistCtxLoader.item) {
                                                artistCtxLoader.item.popup()
                                            }
                                        } else {
                                            root.openBrowse(artistCard.modelData.browseId || "", "")
                                        }
                                    }
                                }

                                Loader {
                                    id: artistCtxLoader
                                    active: false
                                    sourceComponent: Controls.Menu {
                                        Controls.MenuItem {
                                            text: i18n("Open Artist")
                                            icon.name: "view-media-artist"
                                            onTriggered: root.openBrowse(artistCard.modelData.browseId || "", "")
                                        }
                                        Controls.MenuItem {
                                            text: artistCard.isFollowed ? i18n("Unfollow Artist") : i18n("Follow Artist")
                                            icon.name: artistCard.isFollowed ? "list-remove-user" : "list-add-user"
                                            onTriggered: appController.toggleFollowArtist(
                                                artistCard.modelData.browseId || "",
                                                artistCard.modelData.title || "",
                                                artistCard.isFollowed)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Copy Link")
                                            icon.name: "edit-copy"
                                            onTriggered: appController.copyBrowseLink(artistCard.modelData.browseId || "", "")
                                        }
                                    }
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    spacing: 8

                                    Item {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: width
                                        Layout.minimumHeight: width

                                        Kirigami.ShadowedRectangle {
                                            anchors.fill: parent
                                            radius: width / 2
                                            color: Theme.bgCard
                                            shadow.size: artistCard.hovered ? Theme.px(22) : Theme.px(12)
                                            shadow.yOffset: artistCard.hovered ? Theme.px(8) : Theme.px(4)
                                            shadow.color: Theme.shadowColor

                                            RoundedImage {
                                                anchors.fill: parent
                                                source: artistCard.modelData.imageSource || ""
                                                radius: width / 2
                                                maxDecodeSize: 256
                                                hoverZoom: true
                                                forceZoom: artistCard.hovered
                                                placeholderColor: Theme.bgSurface
                                                fallbackIcon: "view-media-artist"
                                                fallbackIconSize: 42
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignHCenter
                                            text: artistCard.modelData.title || ""
                                            color: Theme.textPrimary
                                            font.pixelSize: Theme.fontBody
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignHCenter
                                            text: artistCard.isFollowed
                                                  ? (artistCard.modelData.subtitle || i18n("Subscribed"))
                                                  : (artistCard.modelData.subtitle || i18n("Library Artist"))
                                            color: artistCard.isFollowed ? Theme.accent : Theme.textSecondary
                                            font.pixelSize: Theme.fontSm
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Shelves for Playlists tab (tab 1)
                Repeater {
                    model: appController.activeLibraryTab === 1
                           ? appController.libraryShelvesModel
                           : null
                    delegate: ShelfCarousel {
                        Layout.fillWidth: true
                        onOpenBrowse: function(bId, p) { root.openBrowse(bId, p) }
                        onItemActivated: function(item) { appController.playShelfItem(item) }
                        onOpenTrackContextMenu: function(item) { appController.playNextFromMap(item) }
                    }
                }

                // Empty Downloads placeholder (tab 6)
                Kirigami.PlaceholderMessage {
                    Layout.fillWidth: true
                    Layout.margins: 48
                    visible: appController.activeLibraryTab === 6
                             && appController.libraryTracksModel.totalCount === 0
                    icon.name: "download"
                    text: i18n("No offline downloads yet")
                    explanation: i18n("Use Download on any track, album, or playlist to listen instantly offline.")
                }

                // Play / Shuffle + Filter / Sort Toolbar for Track Tabs (Liked Songs, History, Uploads, Downloads)
                Flow {
                    visible: appController.activeLibraryTab !== 2
                             && appController.activeLibraryTab !== 3
                             && appController.libraryTracksModel.totalCount > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 28
                    Layout.bottomMargin: 8
                    spacing: 10

                    Rectangle {
                        implicitWidth: libPlayRow.implicitWidth + Theme.px(24)
                        implicitHeight: Theme.px(34)
                        radius: Theme.radiusPill
                        color: libPlayMouse.containsMouse ? Theme.accentHover : Theme.accent
                        opacity: appController.libraryTracksModel.count > 0 ? 1.0 : 0.45

                        RowLayout {
                            id: libPlayRow
                            anchors.centerIn: parent
                            spacing: 6
                            Kirigami.Icon {
                                source: "media-playback-start"
                                Layout.preferredWidth: Theme.iconMd
                                Layout.preferredHeight: Theme.iconMd
                                color: Theme.onAccent
                            }
                            Controls.Label {
                                text: i18n("Play")
                                color: Theme.onAccent
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                            }
                        }

                        MouseArea {
                            id: libPlayMouse
                            anchors.fill: parent
                            enabled: appController.libraryTracksModel.count > 0
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: appController.playLibraryAll(false)
                        }
                    }

                    Rectangle {
                        implicitWidth: libShufRow.implicitWidth + Theme.px(24)
                        implicitHeight: Theme.px(34)
                        radius: Theme.radiusPill
                        color: libShufMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
                        opacity: appController.libraryTracksModel.count > 0 ? 1.0 : 0.45
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }

                        RowLayout {
                            id: libShufRow
                            anchors.centerIn: parent
                            spacing: 6
                            Kirigami.Icon {
                                source: "media-playlist-shuffle"
                                Layout.preferredWidth: Theme.iconMd
                                Layout.preferredHeight: Theme.iconMd
                                color: Theme.textPrimary
                            }
                            Controls.Label {
                                text: i18n("Shuffle")
                                color: Theme.textPrimary
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.Medium
                            }
                        }

                        MouseArea {
                            id: libShufMouse
                            anchors.fill: parent
                            enabled: appController.libraryTracksModel.count > 0
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: appController.playLibraryAll(true)
                        }
                    }

                    Rectangle {
                        visible: appController.activeLibraryTab === 0
                                 && authManager.signedIn
                                 && !authManager.anonymousMode
                                 && appController.libraryTracksModel.totalCount > 0
                        implicitWidth: libCleanupRow.implicitWidth + Theme.px(24)
                        implicitHeight: Theme.px(34)
                        radius: Theme.radiusPill
                        color: libCleanupMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
                        Behavior on color { ColorAnimation { duration: Theme.durFast } }

                        RowLayout {
                            id: libCleanupRow
                            anchors.centerIn: parent
                            spacing: 6
                            Kirigami.Icon {
                                source: "edit-clear-list"
                                Layout.preferredWidth: Theme.iconMd
                                Layout.preferredHeight: Theme.iconMd
                                color: Theme.accent
                            }
                            Controls.Label {
                                text: i18n("Clean Up")
                                color: Theme.textPrimary
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.Medium
                            }
                        }

                        MouseArea {
                            id: libCleanupMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openLikedTriage()
                        }
                    }

                    Controls.TextField {
                        id: libFilterField
                        width: Theme.px(230)
                        height: Theme.px(34)
                        placeholderText: i18n("Filter tracks…")
                        text: appController.libraryTracksModel.filterText
                        onTextChanged: {
                            if (appController.libraryTracksModel.filterText !== text) {
                                appController.libraryTracksModel.filterText = text
                            }
                        }
                    }

                    Controls.ComboBox {
                        width: Theme.px(165)
                        height: Theme.px(34)
                        model: [
                            i18n("Sort: Default"),
                            i18n("Sort: Title A–Z"),
                            i18n("Sort: Artist A–Z"),
                            i18n("Sort: Duration"),
                            i18n("Sort: Reverse")
                        ]
                        currentIndex: appController.libraryTracksModel.sortMode
                        onActivated: function(idx) { appController.libraryTracksModel.sortMode = idx }
                    }

                    Controls.Label {
                        height: Theme.px(34)
                        verticalAlignment: Text.AlignVCenter
                        text: appController.libraryTracksModel.count === appController.libraryTracksModel.totalCount
                              ? i18np("%1 track", "%1 tracks", appController.libraryTracksModel.totalCount)
                              : i18n("%1 of %2 tracks", appController.libraryTracksModel.count, appController.libraryTracksModel.totalCount)
                        color: Theme.textMuted
                        font.pixelSize: Theme.fontSm
                    }
                }
            }
        }

        delegate: Item {
            required property int index
            required property var trackMap

            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: trackDel.implicitHeight
            height: implicitHeight

            TrackDelegate {
                id: trackDel
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 28
                anchors.rightMargin: 28
                trackIndex: parent.index
                trackData: parent.trackMap
                isActiveTrack: playbackController.hasTrack
                               && playbackController.currentTrack.videoId === parent.trackMap.videoId

                onPlayRequested: function(idx) { appController.playTrackModelAt(appController.libraryTracksModel, idx) }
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

        footer: Item {
            width: ListView.view ? ListView.view.width : root.width
            implicitHeight: libFooterCol.implicitHeight
            height: implicitHeight

            ColumnLayout {
                id: libFooterCol
                width: parent.width
                spacing: 12

                Item {
                    Layout.preferredHeight: (appController.hasMoreLibrary || appController.libraryLoading) ? 12 : 0
                }

                Controls.Button {
                    visible: appController.hasMoreLibrary && !appController.libraryLoading
                    Layout.alignment: Qt.AlignHCenter
                    text: i18n("Load More")
                    onClicked: appController.loadMoreLibrary()
                }

                Controls.BusyIndicator {
                    visible: appController.libraryLoading
                             && (appController.libraryTracksModel.count > 0
                                 || appController.libraryShelvesModel.count > 0
                                 || (appController.activeLibraryTab === 2 && appController.libraryAlbums.length > 0)
                                 || (appController.activeLibraryTab === 3 && appController.libraryArtists.length > 0))
                    running: visible && (!Window.window || Window.window.visible)
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }
    }

    Kirigami.Dialog {
        id: createPlaylistDialog
        title: i18n("Create Playlist")
        preferredWidth: 420
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel

        customFooterActions: [
            Kirigami.Action {
                text: i18n("Create")
                icon.name: "list-add"
                enabled: plNameField.text.trim().length > 0
                onTriggered: {
                    appController.createPlaylist(plNameField.text, plDescField.text, plPrivacyBox.currentText)
                    plNameField.text = ""
                    plDescField.text = ""
                    createPlaylistDialog.close()
                }
            }
        ]

        ColumnLayout {
            spacing: Kirigami.Units.mediumSpacing
            Controls.TextField {
                id: plNameField
                Layout.fillWidth: true
                placeholderText: i18n("Playlist title")
            }
            Controls.TextField {
                id: plDescField
                Layout.fillWidth: true
                placeholderText: i18n("Description (optional)")
            }
            Controls.ComboBox {
                id: plPrivacyBox
                Layout.fillWidth: true
                model: ["PRIVATE", "UNLISTED", "PUBLIC"]
            }
        }
    }
}
