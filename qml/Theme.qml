pragma Singleton
import QtQuick

// Design tokens: the bright neon palette Denys chose.
QtObject {
    readonly property color background: "#040a12"
    readonly property color card: "#0a1326"
    readonly property color muted: "#14203a"
    readonly property color secondary: "#1d3258"
    readonly property color border: "#1d3258"
    readonly property color foreground: "#eaf4ff"
    readonly property color mutedText: "#8ea6cf"
    readonly property color accent: "#2de2e6"
    readonly property color accentText: "#03121a"
    readonly property color info: "#4d9fff"
    readonly property color warning: "#ffbe3c"
    readonly property color violet: "#a078ff"
    readonly property color rose: "#ff3d8e"
    readonly property color destructive: "#ff4c56"
    readonly property color ring: "#ffffff"
    readonly property color good: "#46f096"

    readonly property string sans: "IBM Plex Sans"
    readonly property string mono: "JetBrains Mono"
    readonly property int small: 11
    readonly property int body: 12
    readonly property int title: 15
    readonly property int display: 20
}
