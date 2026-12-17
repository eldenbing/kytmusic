import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0
import "components"

Kirigami.ScrollablePage {
    id: root
    objectName: "statsPage"

    title: i18n("Listening Stats")
    leftPadding: 0
    rightPadding: 0
    topPadding: 16
    bottomPadding: 28

    background: Rectangle { color: Theme.bgCanvas }

    signal openBrowse(string browseId, string params)
    signal addTrackToPlaylist(var track)
    signal switchVersion(var track)

    readonly property var stats: appController.listeningStats
    readonly property int totalPlays: stats.totalPlays || 0
    readonly property var dailyList: stats.dailyActivity || []
    readonly property var topTracksList: stats.topTracks || []
    readonly property var topArtistsList: stats.topArtists || []
    readonly property var topAlbumsList: stats.topAlbums || []

    Component.onCompleted: appController.loadListeningStats()

    component KpiCard: Rectangle {
        id: kpi
        property string labelText: ""
        property string valueText: "0"
        property string subText: ""
        property string iconName: "view-statistics"

        Layout.fillWidth: true
        implicitHeight: kpiRow.implicitHeight + Theme.px(32)
        radius: 16
        color: Theme.bgSurface
        border.width: Theme.isOled ? 1 : 0
        border.color: Theme.hairline

        RowLayout {
            id: kpiRow
            anchors.fill: parent
            anchors.margins: Theme.px(16)
            spacing: Theme.px(14)

            Rectangle {
                Layout.preferredWidth: Theme.px(42)
                Layout.preferredHeight: Theme.px(42)
                Layout.alignment: Qt.AlignVCenter
                radius: width / 2
                color: Theme.accentSubtle

                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: Theme.iconLg
                    height: Theme.iconLg
                    source: kpi.iconName
                    color: Theme.accent
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 2

                Controls.Label {
                    Layout.fillWidth: true
                    text: kpi.labelText
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSm
                    elide: Text.ElideRight
                }

                Controls.Label {
                    Layout.fillWidth: true
                    text: kpi.valueText
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontDisplay
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                Controls.Label {
                    visible: kpi.subText.length > 0
                    Layout.fillWidth: true
                    text: kpi.subText
                    color: Theme.textMuted
                    font.pixelSize: Theme.fontXs
                    elide: Text.ElideRight
                }
            }
        }
    }

    ColumnLayout {
        spacing: 22

        // Header Bar + Timeframe Selector + Reset
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 2

                Controls.Label {
                    Layout.fillWidth: true
                    text: i18n("Local Wrapped")
                    color: Theme.textPrimary
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }

                Controls.Label {
                    Layout.fillWidth: true
                    text: i18n("Real listening activity stored privately on this device")
                    color: Theme.textSecondary
                    font.pixelSize: Theme.fontSm
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                implicitWidth: tfRow.implicitWidth + Theme.px(8)
                implicitHeight: Theme.px(36)
                radius: Theme.radiusPill
                color: Theme.bgSurface

                RowLayout {
                    id: tfRow
                    anchors.centerIn: parent
                    spacing: 4

                    Repeater {
                        model: [
                            { id: "7d", label: i18n("7 Days") },
                            { id: "30d", label: i18n("30 Days") },
                            { id: "all", label: i18n("All Time") }
                        ]

                        delegate: Item {
                            id: tfPill
                            required property var modelData
                            readonly property bool active: appController.statsTimeframe === modelData.id
                            implicitWidth: tfLbl.implicitWidth + Theme.px(22)
                            implicitHeight: Theme.px(28)

                            Rectangle {
                                anchors.fill: parent
                                radius: Theme.radiusPill
                                color: tfPill.active
                                       ? Theme.accent
                                       : (tfMouse.containsMouse ? Theme.hoverOverlayStrong : "transparent")
                                Behavior on color { ColorAnimation { duration: Theme.durFast } }
                            }

                            Controls.Label {
                                id: tfLbl
                                anchors.centerIn: parent
                                text: tfPill.modelData.label
                                color: tfPill.active
                                       ? Theme.onAccent
                                       : (tfMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary)
                                font.pixelSize: Theme.fontSm
                                font.weight: tfPill.active ? Font.DemiBold : Font.Medium
                            }

                            MouseArea {
                                id: tfMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appController.loadListeningStats(tfPill.modelData.id)
                            }
                        }
                    }
                }
            }

            Controls.ToolButton {
                id: resetStatsBtn
                flat: true
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                visible: root.totalPlays > 0
                leftPadding: Theme.px(14)
                rightPadding: Theme.px(14)
                implicitHeight: Theme.px(36)
                text: i18n("Reset")
                onClicked: clearStatsDialog.open()

                background: Rectangle {
                    radius: Theme.radiusPill
                    color: resetStatsBtn.hovered ? Theme.withAlpha(Theme.danger, 0.16) : Theme.bgSurface
                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                }

                contentItem: RowLayout {
                    spacing: Theme.px(6)
                    Kirigami.Icon {
                        source: "edit-clear-all"
                        Layout.preferredWidth: Theme.iconSm
                        Layout.preferredHeight: Theme.iconSm
                        color: resetStatsBtn.hovered ? Theme.danger : Theme.textSecondary
                    }
                    Controls.Label {
                        text: resetStatsBtn.text
                        color: resetStatsBtn.hovered ? Theme.danger : Theme.textSecondary
                        font.pixelSize: Theme.fontSm
                        font.weight: Font.Medium
                    }
                }
            }
        }

        // Anonymous mode notice
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            visible: authManager.anonymousMode
            type: Kirigami.MessageType.Information
            text: i18n("Anonymous Mode is active — new plays are not recorded to Listening Stats or scrobbled.")
        }

        // Empty State
        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.margins: 48
            visible: root.totalPlays === 0
            icon.name: "view-statistics"
            text: i18n("No listening stats yet")
            explanation: i18n("Listen to tracks for at least 30 seconds (or half of a short track) to build your local wrapped history.")
        }

        // Summary KPI Cards
        GridLayout {
            visible: root.totalPlays > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            columns: width < Theme.px(640) ? 1 : 3
            columnSpacing: 14
            rowSpacing: 14

            KpiCard {
                labelText: i18n("Time Listened")
                valueText: root.stats.totalListenedFormatted || "0m"
                subText: appController.statsTimeframe === "7d"
                         ? i18n("Last 7 days")
                         : (appController.statsTimeframe === "30d" ? i18n("Last 30 days") : i18n("All recorded history"))
                iconName: "chronometer"
            }

            KpiCard {
                labelText: i18n("Tracks Played")
                valueText: String(root.totalPlays)
                subText: i18np("%1 unique track", "%1 unique tracks", root.stats.uniqueTracks || 0)
                iconName: "view-media-track"
            }

            KpiCard {
                labelText: i18n("Unique Artists")
                valueText: String(root.stats.uniqueArtists || 0)
                subText: i18np("%1 album", "%1 albums", root.stats.uniqueAlbums || 0)
                iconName: "view-media-artist"
            }
        }

        // Daily Listening Activity Chart
        Rectangle {
            visible: root.totalPlays > 0 && root.dailyList.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            implicitHeight: chartCol.implicitHeight + Theme.px(32)
            radius: 16
            color: Theme.bgSurface
            border.width: Theme.isOled ? 1 : 0
            border.color: Theme.hairline

            ColumnLayout {
                id: chartCol
                anchors.fill: parent
                anchors.margins: Theme.px(18)
                spacing: Theme.px(14)

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.dailyList.length <= 7
                              ? i18n("Daily Activity (Last 7 Days)")
                              : i18n("Daily Activity (Last 14 Days)")
                        color: Theme.textPrimary
                        font.pixelSize: Theme.fontHeading
                        font.weight: Font.Bold
                    }

                    Rectangle {
                        radius: Theme.radiusPill
                        color: Theme.glassElevated
                        implicitWidth: peakLbl.implicitWidth + Theme.px(16)
                        implicitHeight: Theme.px(24)

                        Controls.Label {
                            id: peakLbl
                            anchors.centerIn: parent
                            text: i18n("Peak: %1 min", root.stats.maxDailyMinutes || 0)
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontXs
                            font.weight: Font.DemiBold
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.px(136)
                    spacing: Theme.px(6)

                    Repeater {
                        model: root.dailyList
                        delegate: ColumnLayout {
                            id: dayCol
                            required property int index
                            required property var modelData

                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: Theme.px(6)

                            Item {
                                id: barArea
                                Layout.fillWidth: true
                                Layout.fillHeight: true

                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.bottom: parent.bottom
                                    width: Math.min(Theme.px(30), Math.max(Theme.px(10), barArea.width * 0.65))
                                    height: parent.height
                                    radius: width / 2
                                    color: Theme.withAlpha(Theme.textPrimary, Theme.isDark ? 0.05 : 0.06)
                                }

                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.bottom: parent.bottom
                                    width: Math.min(Theme.px(30), Math.max(Theme.px(10), barArea.width * 0.65))
                                    height: (dayCol.modelData.listenedSeconds || 0) > 0
                                            ? Math.max(Theme.px(5), Math.round(barArea.height * (dayCol.modelData.ratio || 0)))
                                            : 0
                                    radius: width / 2
                                    color: dayMouse.containsMouse ? Theme.accentHover : Theme.accent
                                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                }

                                MouseArea {
                                    id: dayMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                }

                                Controls.ToolTip.text: i18n("%1 • %2 min (%3 plays)",
                                                           dayCol.modelData.dayLabel || "",
                                                           dayCol.modelData.minutes || 0,
                                                           dayCol.modelData.playCount || 0)
                                Controls.ToolTip.visible: dayMouse.containsMouse
                                Controls.ToolTip.delay: 150
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: {
                                    const showAll = root.dailyList.length <= 7
                                    return (showAll || dayCol.index % 2 === 0 || dayCol.index === root.dailyList.length - 1)
                                           ? (dayCol.modelData.dayLabel || "")
                                           : ""
                                }
                                color: dayMouse.containsMouse ? Theme.textPrimary : Theme.textMuted
                                font.pixelSize: Theme.fontXs
                                elide: Text.ElideNone
                            }
                        }
                    }
                }
            }
        }

        // Top Tracks
        ColumnLayout {
            visible: root.topTracksList.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 10

            SectionHeader {
                Layout.fillWidth: true
                title: i18n("Top Tracks")
                badgeText: String(root.topTracksList.length)
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: root.topTracksList
                    delegate: Item {
                        id: statTrackRow
                        required property int index
                        required property var modelData
                        readonly property bool isActive: playbackController.hasTrack
                                                         && playbackController.currentTrack.videoId === (modelData.videoId || "")
                        readonly property bool hoveredRow: statRowHover.hovered && Theme.hoveredTrackDelegate === statTrackRow

                        Layout.fillWidth: true
                        implicitHeight: Theme.px(58)

                        HoverHandler {
                            id: statRowHover
                            onHoveredChanged: {
                                if (hovered) {
                                    Theme.hoveredTrackDelegate = statTrackRow
                                } else if (Theme.hoveredTrackDelegate === statTrackRow) {
                                    Theme.hoveredTrackDelegate = null
                                }
                            }
                        }

                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusNav
                            color: statTrackRow.isActive
                                   ? Theme.accentSubtle
                                   : (statTrackRow.hoveredRow ? Theme.bgCardHover : "transparent")
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }

                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            onClicked: function(mouse) {
                                if (mouse.button === Qt.RightButton) {
                                    statTrackMenuLoader.active = true
                                    if (statTrackMenuLoader.item) {
                                        statTrackMenuLoader.item.popup()
                                    }
                                } else {
                                    appController.playTrackFromMap(statTrackRow.modelData)
                                }
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 12

                            Controls.Label {
                                Layout.preferredWidth: Theme.px(28)
                                horizontalAlignment: Text.AlignCenter
                                text: "#" + (statTrackRow.modelData.rank || (statTrackRow.index + 1))
                                color: (statTrackRow.index < 3 || statTrackRow.isActive) ? Theme.accent : Theme.textMuted
                                font.pixelSize: Theme.fontSm
                                font.weight: statTrackRow.index < 3 ? Font.Bold : Font.Medium
                            }

                            RoundedImage {
                                Layout.preferredWidth: Theme.trackThumbSize
                                Layout.preferredHeight: Theme.trackThumbSize
                                Layout.minimumWidth: Theme.trackThumbSize
                                Layout.minimumHeight: Theme.trackThumbSize
                                radius: Theme.radiusControl
                                maxDecodeSize: 96
                                source: statTrackRow.modelData.imageSource || ""
                                fallbackIcon: "media-optical"
                                fallbackIconSize: Theme.iconLg
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 2

                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: statTrackRow.modelData.title || ""
                                    color: statTrackRow.isActive ? Theme.accent : Theme.textPrimary
                                    font.pixelSize: Theme.fontBody
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }

                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: {
                                        const art = statTrackRow.modelData.artistDisplay || ""
                                        const alb = statTrackRow.modelData.albumTitle || ""
                                        return (art.length > 0 && alb.length > 0) ? (art + " • " + alb) : (art || alb)
                                    }
                                    color: Theme.textSecondary
                                    font.pixelSize: Theme.fontSm
                                    elide: Text.ElideRight
                                }
                            }

                            Rectangle {
                                radius: Theme.radiusPill
                                color: Theme.glassElevated
                                implicitWidth: playBadgeLbl.implicitWidth + Theme.px(16)
                                implicitHeight: Theme.px(24)

                                Controls.Label {
                                    id: playBadgeLbl
                                    anchors.centerIn: parent
                                    text: i18np("%1 play", "%1 plays", statTrackRow.modelData.playCount || 0)
                                    color: Theme.textPrimary
                                    font.pixelSize: Theme.fontXs
                                    font.weight: Font.DemiBold
                                }
                            }

                            Controls.Label {
                                Layout.preferredWidth: Theme.px(56)
                                horizontalAlignment: Text.AlignRight
                                text: statTrackRow.modelData.listenedFormatted || ""
                                color: Theme.textMuted
                                font.pixelSize: Theme.fontSm
                            }

                            Controls.ToolButton {
                                id: statMoreBtn
                                flat: true
                                hoverEnabled: true
                                padding: 0
                                implicitWidth: Theme.px(30)
                                implicitHeight: Theme.px(30)
                                focusPolicy: Qt.NoFocus
                                Accessible.name: i18n("More options")
                                onClicked: {
                                    statTrackMenuLoader.active = true
                                    if (statTrackMenuLoader.item) {
                                        statTrackMenuLoader.item.popup(statMoreBtn, 0, statMoreBtn.height)
                                    }
                                }

                                background: Rectangle {
                                    radius: Theme.radiusPill
                                    color: statMoreBtn.hovered ? Theme.hoverOverlayStrong : "transparent"
                                    Behavior on color { ColorAnimation { duration: Theme.durFast } }
                                }
                                contentItem: Item {
                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        width: Theme.iconMd
                                        height: Theme.iconMd
                                        source: "overflow-menu"
                                        color: statMoreBtn.hovered ? Theme.textPrimary : Theme.textSecondary
                                    }
                                }

                                Loader {
                                    id: statTrackMenuLoader
                                    active: false
                                    sourceComponent: Controls.Menu {
                                        Controls.MenuItem {
                                            text: i18n("Play Now")
                                            icon.name: "media-playback-start"
                                            onTriggered: appController.playTrackFromMap(statTrackRow.modelData)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Play Next")
                                            icon.name: "media-skip-forward"
                                            onTriggered: appController.playNextFromMap(statTrackRow.modelData)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Add to Queue")
                                            icon.name: "media-playlist-append"
                                            onTriggered: appController.enqueueFromMap(statTrackRow.modelData)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Add to Playlist…")
                                            icon.name: "list-add"
                                            onTriggered: root.addTrackToPlaylist(statTrackRow.modelData)
                                        }
                                        Controls.MenuItem {
                                            text: i18n("Switch Version…")
                                            icon.name: "view-refresh"
                                            onTriggered: root.switchVersion(statTrackRow.modelData)
                                        }
                                        Controls.MenuItem {
                                            visible: (statTrackRow.modelData.primaryArtistBrowseId || "").length > 0
                                            height: visible ? implicitHeight : 0
                                            text: i18n("Go to Artist")
                                            icon.name: "view-media-artist"
                                            onTriggered: root.openBrowse(statTrackRow.modelData.primaryArtistBrowseId, "")
                                        }
                                        Controls.MenuItem {
                                            visible: (statTrackRow.modelData.albumBrowseId || "").length > 0
                                            height: visible ? implicitHeight : 0
                                            text: i18n("Go to Album")
                                            icon.name: "media-album-cover"
                                            onTriggered: root.openBrowse(statTrackRow.modelData.albumBrowseId, "")
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Top Artists
        ColumnLayout {
            visible: root.topArtistsList.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 12

            SectionHeader {
                Layout.fillWidth: true
                title: i18n("Top Artists")
                badgeText: String(root.topArtistsList.length)
            }

            Flow {
                Layout.fillWidth: true
                spacing: 14

                Repeater {
                    model: root.topArtistsList
                    delegate: Item {
                        id: artistCard
                        required property int index
                        required property var modelData
                        readonly property bool canOpen: (modelData.browseId || "").length > 0

                        width: Theme.px(164)
                        implicitHeight: artistCol.implicitHeight + Theme.px(20)

                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusArtworkLg
                            color: artistMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }

                        MouseArea {
                            id: artistMouse
                            anchors.fill: parent
                            enabled: artistCard.canOpen
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: root.openBrowse(artistCard.modelData.browseId, "")
                        }

                        ColumnLayout {
                            id: artistCol
                            anchors.fill: parent
                            anchors.margins: Theme.px(12)
                            spacing: Theme.px(8)

                            Item {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.preferredWidth: Theme.px(124)
                                Layout.preferredHeight: Theme.px(124)

                                RoundedImage {
                                    anchors.fill: parent
                                    radius: width / 2
                                    maxDecodeSize: 256
                                    source: artistCard.modelData.imageSource || ""
                                    fallbackIcon: "view-media-artist"
                                    fallbackIconSize: Theme.px(36)
                                }

                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    radius: Theme.radiusPill
                                    color: artistCard.index === 0 ? Theme.accent : Qt.rgba(0, 0, 0, 0.7)
                                    implicitWidth: artistRankLbl.implicitWidth + Theme.px(12)
                                    implicitHeight: Theme.px(20)

                                    Controls.Label {
                                        id: artistRankLbl
                                        anchors.centerIn: parent
                                        text: "#" + (artistCard.modelData.rank || (artistCard.index + 1))
                                        color: "#FFFFFF"
                                        font.pixelSize: Theme.px(10)
                                        font.weight: Font.Bold
                                    }
                                }
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: artistCard.modelData.name || ""
                                color: Theme.textPrimary
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: i18np("%1 play • %2", "%1 plays • %2",
                                            artistCard.modelData.playCount || 0,
                                            artistCard.modelData.listenedFormatted || "")
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontXs
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }

        // Top Albums
        ColumnLayout {
            visible: root.topAlbumsList.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            spacing: 12

            SectionHeader {
                Layout.fillWidth: true
                title: i18n("Top Albums")
                badgeText: String(root.topAlbumsList.length)
            }

            Flow {
                Layout.fillWidth: true
                spacing: 14

                Repeater {
                    model: root.topAlbumsList
                    delegate: Item {
                        id: albumCard
                        required property int index
                        required property var modelData
                        readonly property bool canOpen: (modelData.browseId || "").length > 0

                        width: Theme.px(164)
                        implicitHeight: albumCol.implicitHeight + Theme.px(20)

                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusArtworkLg
                            color: albumMouse.containsMouse ? Theme.bgCardHover : Theme.bgSurface
                            Behavior on color { ColorAnimation { duration: Theme.durFast } }
                        }

                        MouseArea {
                            id: albumMouse
                            anchors.fill: parent
                            enabled: albumCard.canOpen
                            hoverEnabled: true
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: root.openBrowse(albumCard.modelData.browseId, "")
                        }

                        ColumnLayout {
                            id: albumCol
                            anchors.fill: parent
                            anchors.margins: Theme.px(12)
                            spacing: Theme.px(8)

                            Item {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.preferredWidth: Theme.px(140)
                                Layout.preferredHeight: Theme.px(140)

                                RoundedImage {
                                    anchors.fill: parent
                                    radius: Theme.radiusCard
                                    maxDecodeSize: 256
                                    source: albumCard.modelData.imageSource || ""
                                    fallbackIcon: "media-album-cover"
                                    fallbackIconSize: Theme.px(36)
                                }

                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.margins: 6
                                    radius: Theme.radiusPill
                                    color: albumCard.index === 0 ? Theme.accent : Qt.rgba(0, 0, 0, 0.72)
                                    implicitWidth: albumRankLbl.implicitWidth + Theme.px(12)
                                    implicitHeight: Theme.px(20)

                                    Controls.Label {
                                        id: albumRankLbl
                                        anchors.centerIn: parent
                                        text: "#" + (albumCard.modelData.rank || (albumCard.index + 1))
                                        color: "#FFFFFF"
                                        font.pixelSize: Theme.px(10)
                                        font.weight: Font.Bold
                                    }
                                }
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                text: albumCard.modelData.title || ""
                                color: Theme.textPrimary
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                text: {
                                    const plays = i18np("%1 play", "%1 plays", albumCard.modelData.playCount || 0)
                                    const art = albumCard.modelData.artist || ""
                                    return art.length > 0 ? (art + " • " + plays) : plays
                                }
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontXs
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }
    }

    Kirigami.Dialog {
        id: clearStatsDialog
        title: i18n("Reset Listening Stats?")
        preferredWidth: 380
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Cancel

        customFooterActions: [
            Kirigami.Action {
                text: i18n("Clear Stats")
                icon.name: "edit-clear-all"
                onTriggered: {
                    appController.clearListeningStats()
                    clearStatsDialog.close()
                }
            }
        ]

        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: i18n("This will permanently delete all local listening stats and play counts stored on this device.")
        }
    }
}
