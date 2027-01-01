import QtQuick
import QtQuick.Controls

Button {
    id: b
    property color accent: "#2de2e6"
    property bool solid: false
    implicitHeight: 30
    font.pixelSize: 12
    font.weight: Font.DemiBold
    hoverEnabled: true
    leftPadding: 4; rightPadding: 4
    contentItem: Text {
        text: b.text; font: b.font
        color: b.solid || b.checked ? "#03121a" : "#d6e4ff"
        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        fontSizeMode: Text.HorizontalFit; minimumPixelSize: 9
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: 8
        color: b.solid || b.checked ? b.accent : Qt.rgba(b.accent.r, b.accent.g, b.accent.b, b.down ? 0.3 : b.hovered ? 0.16 : 0.06)
        border.color: Qt.rgba(b.accent.r, b.accent.g, b.accent.b, b.hovered || b.checked ? 0.95 : 0.35)
        Behavior on color { ColorAnimation { duration: 140 } }
        Rectangle {
            anchors.fill: parent; anchors.margins: -3; radius: 11; color: "transparent"
            border.width: 3; border.color: b.accent
            opacity: b.solid ? (b.hovered ? 0.45 : 0.22) : 0
        }
    }
    scale: down ? 0.97 : 1
    Behavior on scale { NumberAnimation { duration: 90 } }
}
