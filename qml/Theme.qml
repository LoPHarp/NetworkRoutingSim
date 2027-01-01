pragma Singleton
import QtQuick

// Design tokens: "Data-Dense Dashboard" layout with the "Developer Tool" palette.
QtObject {
    readonly property color background: "#0f172a"
    readonly property color card: "#1b2336"
    readonly property color muted: "#272f42"
    readonly property color secondary: "#334155"
    readonly property color border: "#334155"
    readonly property color foreground: "#f8fafc"
    readonly property color mutedText: "#94a3b8"
    readonly property color accent: "#22c55e"
    readonly property color accentText: "#0f172a"
    readonly property color info: "#38bdf8"
    readonly property color warning: "#fbbf24"
    readonly property color violet: "#a78bfa"
    readonly property color rose: "#f472b6"
    readonly property color destructive: "#ef4444"
    readonly property color ring: "#ffffff"

    readonly property string sans: "IBM Plex Sans"
    readonly property string mono: "JetBrains Mono"
    readonly property int small: 11
    readonly property int body: 12
    readonly property int title: 15
    readonly property int display: 20
}
