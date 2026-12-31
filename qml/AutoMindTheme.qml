pragma Singleton

import QtQuick

QtObject {
    readonly property color background: "#050a14"
    readonly property color surface: "#091525"
    readonly property color surfaceElevated: "#101f34"
    readonly property color surfaceGlass: "#b80a1424"
    readonly property color border: "#294866"
    readonly property color borderStrong: "#168cff"
    readonly property color accent: "#168cff"
    readonly property color accentBright: "#42c4ff"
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
    readonly property int sidebarWidth: 264
    readonly property int headerHeight: 68
    readonly property int controlHeight: 44
}
