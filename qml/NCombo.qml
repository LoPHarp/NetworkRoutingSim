import QtQuick
import QtQuick.Controls.Basic

Column {
    id: root
    property string label
    property var model: []
    property int current: 0
    signal picked(int i)
    spacing: 2
    Text { text: root.label; color: Theme.mutedText; font.family: Theme.sans; font.pixelSize: Theme.small }
    ComboBox {
        id: box
        width: root.width; height: 28
        model: root.model
        currentIndex: root.current
        Accessible.name: root.label
        // a new list or a user's pick drops the binding, so put it back
        function sync() { currentIndex = Qt.binding(() => root.current) }
        onActivated: (i) => { root.picked(i); sync() }
        onModelChanged: Qt.callLater(sync)
        font.family: Theme.mono; font.pixelSize: Theme.body
        contentItem: Text { leftPadding: 8; text: box.displayText; color: Theme.foreground; font: box.font; verticalAlignment: Text.AlignVCenter }
        background: Rectangle { radius: 6; color: Theme.muted; border.color: box.visualFocus ? Theme.ring : Theme.border }
        indicator: Text { x: box.width - 18; anchors.verticalCenter: parent.verticalCenter; text: "▾"; color: Theme.accent; font.pixelSize: 12 }
        delegate: ItemDelegate {
            width: box.width; height: 24; padding: 0
            highlighted: box.highlightedIndex === index
            contentItem: Text { leftPadding: 8; text: modelData; color: Theme.foreground; font: box.font; verticalAlignment: Text.AlignVCenter }
            background: Rectangle { color: highlighted ? Theme.secondary : "transparent" }
        }
        popup: Popup {
            y: box.height + 2; width: box.width; padding: 2
            height: Math.min(contentItem.implicitHeight + 4, 300)
            contentItem: ListView { clip: true; implicitHeight: contentHeight; model: box.delegateModel; currentIndex: box.highlightedIndex }
            background: Rectangle { radius: 6; color: Theme.card; border.color: Theme.accent }
        }
    }
}
