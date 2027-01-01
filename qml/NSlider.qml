import QtQuick
import QtQuick.Controls

Column {
    id: root
    property string label
    property real from: 0
    property real to: 100
    property real step: 1
    property real value: 0
    property int decimals: 0
    signal moved(real v)
    spacing: 0
    Item {
        width: root.width; height: 16
        Text { text: root.label; color: "#8ea6cf"; font.pixelSize: 11 }
        Text { anchors.right: parent.right; text: root.value.toFixed(root.decimals); color: "#2de2e6"; font.pixelSize: 12; font.bold: true }
    }
    Slider {
        id: s
        width: root.width; height: 20; padding: 0
        from: root.from; to: root.to; stepSize: root.step
        value: root.value
        onMoved: root.moved(value)
        background: Rectangle {
            y: 8; width: s.width; height: 4; radius: 2; color: "#17253f"
            Rectangle { width: s.visualPosition * parent.width; height: 4; radius: 2; color: "#2de2e6" }
        }
        handle: Rectangle {
            x: s.visualPosition * (s.width - width); y: 3
            width: 14; height: 14; radius: 7; color: "#03121a"
            border.color: "#2de2e6"; border.width: s.pressed ? 4 : 3
        }
    }
}
