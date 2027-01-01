import QtQuick
import QtQuick.Controls.Basic

Button {
    id: b
    property color accent: Theme.accent
    property bool solid: false
    property string glyph: ""
    implicitHeight: 32
    leftPadding: 8; rightPadding: 8
    hoverEnabled: true
    font.family: Theme.sans
    font.pixelSize: Theme.body
    font.weight: Font.Medium
    Accessible.name: text
    readonly property color ink: solid ? Theme.accentText : checked ? accent : Theme.foreground

    contentItem: Item {
        implicitWidth: row.implicitWidth
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6
            Icon { visible: b.glyph !== ""; name: b.glyph; color: b.ink; anchors.verticalCenter: parent.verticalCenter; width: 14; height: 14 }
            Text {
                text: b.text; color: b.ink; font: b.font
                width: Math.min(implicitWidth, b.availableWidth - (b.glyph !== "" ? 20 : 0))
                fontSizeMode: Text.HorizontalFit; minimumPixelSize: 9; elide: Text.ElideRight
            }
        }
    }
    background: Rectangle {
        radius: 6
        color: b.solid ? (b.down ? "#16a34a" : b.hovered ? "#4ade80" : b.accent)
             : b.checked ? Qt.rgba(b.accent.r, b.accent.g, b.accent.b, 0.16)
             : b.down ? Theme.secondary : b.hovered ? Theme.muted : "transparent"
        border.width: b.visualFocus ? 2 : 1
        border.color: b.visualFocus ? Theme.ring : b.checked || b.solid ? b.accent : Theme.border
        Behavior on color { ColorAnimation { duration: 150 } }
    }
}
