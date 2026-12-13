import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kytmusic 1.0

Item {
    id: root

    property url source: ""
    property real radius: Theme.radiusCard
    property bool hoverZoom: false
    property bool forceZoom: false
    property real zoomMax: 1.04
    property color placeholderColor: Theme.bgElevated
    property string fallbackIcon: "media-optical"
    property int fallbackIconSize: 24
    readonly property bool ready: img.status === Image.Ready
    property real zoom: 1.0

    implicitWidth: 160
    implicitHeight: 160

    readonly property bool softwareRenderer: GraphicsInfo.api === GraphicsInfo.Software
    readonly property real dpr: Math.max(1.0, Screen.devicePixelRatio || 1.0)
    readonly property int physW: Math.max(48, Math.ceil((root.width > 0 ? root.width : root.implicitWidth) * dpr))

    Rectangle {
        anchors.fill: parent
        radius: Math.min(root.radius, Math.min(width, height) / 2)
        color: root.placeholderColor
        visible: !root.ready

        Kirigami.Icon {
            anchors.centerIn: parent
            width: root.fallbackIconSize
            height: root.fallbackIconSize
            source: root.fallbackIcon
            color: Theme.textMuted
            opacity: 0.65
            visible: root.fallbackIcon.length > 0
        }
    }

    Image {
        id: img
        visible: (root.softwareRenderer || shader.status === ShaderEffect.Error) && root.ready
        anchors.fill: parent
        source: root.source
        asynchronous: true
        cache: true
        fillMode: (root.softwareRenderer || shader.status === ShaderEffect.Error)
                  ? Image.PreserveAspectCrop
                  : Image.Stretch
        smooth: true
        mipmap: true
        sourceSize.width: Math.max(root.physW, Math.ceil(root.physW / 64) * 64)
        opacity: visible ? 1.0 : 0.0
        Behavior on opacity {
            NumberAnimation { duration: Theme.durNormal; easing.type: Theme.easeStandard }
        }
    }

    ShaderEffect {
        id: shader
        anchors.fill: parent
        smooth: true
        visible: !root.softwareRenderer && root.ready && status !== ShaderEffect.Error
        opacity: root.ready ? 1.0 : 0.0
        Behavior on opacity {
            NumberAnimation { duration: Theme.durNormal; easing.type: Theme.easeStandard }
        }

        property variant src: img
        property size size: Qt.size(Math.max(1, width), Math.max(1, height))
        property real radius: Math.min(root.radius, Math.min(width, height) / 2)
        property vector4d uvRect: {
            var iw = img.implicitWidth
            var ih = img.implicitHeight
            if (iw <= 0 || ih <= 0 || width <= 0 || height <= 0) {
                return Qt.vector4d(0, 0, 1, 1)
            }
            var scale = Math.max(width / iw, height / ih)
            var w = Math.min(1.0, width / (iw * scale)) / Math.max(1.0, root.zoom)
            var h = Math.min(1.0, height / (ih * scale)) / Math.max(1.0, root.zoom)
            return Qt.vector4d((1.0 - w) / 2.0, (1.0 - h) / 2.0, w, h)
        }
        fragmentShader: "qrc:/qt/qml/org/kde/kytmusic/shaders/rounded.frag.qsb"
    }

    HoverHandler {
        id: hover
        enabled: root.hoverZoom
    }

    states: State {
        name: "zoomed"
        when: root.hoverZoom && (hover.hovered || root.forceZoom)
        PropertyChanges { root.zoom: Math.min(root.zoomMax, 1.04) }
    }

    transitions: Transition {
        NumberAnimation {
            property: "zoom"
            duration: Theme.durSlow
            easing.type: Theme.easeStandard
        }
    }
}
