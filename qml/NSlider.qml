import QtQuick
import QtQuick.Controls.Basic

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
        Text { text: root.label; color: Theme.mutedText; font.family: Theme.sans; font.pixelSize: Theme.small }
        Text { anchors.right: parent.right; text: root.value.toFixed(root.decimals); color: Theme.foreground; font.family: Theme.mono; font.pixelSize: Theme.body }
    }
    Slider {
        id: s
        width: root.width; height: 20; padding: 0
        from: root.from; to: root.to; stepSize: root.step
        value: root.value
        Accessible.name: root.label
        onMoved: root.moved(value)
        background: Rectangle {
            y: 8; width: s.width; height: 4; radius: 2; color: Theme.muted
            Rectangle { width: s.visualPosition * parent.width; height: 4; radius: 2; color: Theme.accent }
        }
        handle: Rectangle {
            x: s.visualPosition * (s.width - width); y: 3
            width: 14; height: 14; radius: 7; color: Theme.foreground
            border.color: s.visualFocus ? Theme.ring : Theme.accent; border.width: s.pressed || s.visualFocus ? 4 : 3
        }
    }
}
