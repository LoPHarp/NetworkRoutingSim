import QtQuick
import QtQuick.Shapes

// Line icons drawn on a 24 x 24 grid.
Item {
    id: root
    property string name
    property color color: Theme.foreground
    implicitWidth: 16; implicitHeight: 16

    readonly property var paths: ({
        select: "M5 3 L19 11 L12 13 L9 20 Z",
        addNode: "M3 12 H21 V20 H3 Z M7 12 L5 5 M17 12 L19 5 M7 16 H8 M11 16 H12",
        addSwitch: "M2 8 H22 V18 H2 Z M6 13 H6.5 M10 13 H10.5 M14 13 H14.5 M18 13 H18.5",
        addPc: "M3 4 H21 V16 H3 Z M12 16 V20 M8 20 H16",
        addServer: "M5 3 H19 V9 H5 Z M5 9 H19 V15 H5 Z M5 15 H19 V21 H5 Z M8 6 H9 M8 12 H9 M8 18 H9",
        addLink: "M9 15 L15 9 M11 6 L13 4 A4.2 4.2 0 0 1 20 11 L18 13 M13 18 L11 20 A4.2 4.2 0 0 1 4 13 L6 11",
        cut: "M13 2 L4 14 H11 L10 22 L20 9 H13 Z",
        erase: "M4 7 H20 M9 7 V4 H15 V7 M6 7 L7 20 H17 L18 7 M10 11 V16 M14 11 V16",
        fit: "M4 9 V4 H9 M15 4 H20 V9 M20 15 V20 H15 M9 20 H4 V15",
        send: "M4 4 L21 12 L4 20 L7 12 Z M7 12 H13",
        play: "M7 4 L20 12 L7 20 Z",
        pause: "M8 5 V19 M16 5 V19",
        traffic: "M3 8 H17 M13 4 L17 8 L13 12 M21 16 H7 M11 12 L7 16 L11 20",
        chaos: "M12 3 L22 20 H2 Z M12 10 V14 M12 17 V17.5",
        learn: "M12 12 V12.5 M8.5 8.5 A5 5 0 0 0 8.5 15.5 M15.5 8.5 A5 5 0 0 1 15.5 15.5 M5.5 5.5 A9 9 0 0 0 5.5 18.5 M18.5 5.5 A9 9 0 0 1 18.5 18.5",
        explain: "M5 5 H9 V9 H5 Z M15 15 H19 V19 H15 Z M9 7 H17 V15",
        repair: "M4 12 L9 17 L20 6",
        stop: "M6 6 H18 V18 H6 Z",
        network: "M9 3 H15 V9 H9 Z M3 15 H9 V21 H3 Z M15 15 H21 V21 H15 Z M12 9 V12 M6 15 V12 H18 V15"
    })

    Shape {
        width: 24; height: 24
        scale: root.width / 24
        transformOrigin: Item.TopLeft
        ShapePath {
            strokeColor: root.color; strokeWidth: 2; fillColor: "transparent"
            capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.paths[root.name] || "" }
        }
    }
}
