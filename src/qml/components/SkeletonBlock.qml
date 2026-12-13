import QtQuick
import org.kde.kytmusic 1.0

Rectangle {
    id: root

    property bool running: true

    radius: Theme.radiusControl
    color: Theme.bgElevated

    SequentialAnimation on opacity {
        running: root.running && root.visible
        loops: Animation.Infinite
        NumberAnimation { from: 0.42; to: 0.88; duration: 800; easing.type: Easing.InOutCubic }
        NumberAnimation { from: 0.88; to: 0.42; duration: 800; easing.type: Easing.InOutCubic }
    }
}
