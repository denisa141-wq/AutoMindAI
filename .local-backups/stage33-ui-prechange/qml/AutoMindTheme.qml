pragma Singleton

import QtQuick

QtObject {
    readonly property color background: "#050b16"
    readonly property color surface: "#0a1424"
    readonly property color surfaceElevated: "#101e32"
    readonly property color surfaceGlass: "#b80a1424"
    readonly property color border: "#24466b"
    readonly property color borderStrong: "#168cff"
    readonly property color accent: "#168cff"
    readonly property color accentBright: "#37b8ff"
    readonly property color textPrimary: "#f4f8ff"
    readonly property color textSecondary: "#a9bad0"
    readonly property color textMuted: "#71849d"
    readonly property color success: "#22d45e"
    readonly property color warning: "#ffbf47"
    readonly property color danger: "#ff5268"
    readonly property color panelShadow: "#99000000"

    readonly property int radiusSmall: 8
    readonly property int radiusMedium: 14
    readonly property int radiusLarge: 20
    readonly property int sidebarWidth: 280
    readonly property int headerHeight: 72
    readonly property int controlHeight: 44
}
