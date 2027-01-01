pragma Singleton
import QtQuick

// Central design tokens for color, type, shape, and motion. Keep all QML views on
// these values so color, type, shape and motion stay consistent.
QtObject {
    id: theme
    // Set by Main.qml from App.reducedMotion. Keeping it as a property on the
    // singleton (rather than reading the App context property here) keeps the
    // theme independent of the engine's root context.
    property bool reducedMotion: false

    // Keep a single reversible transition for all opaque palette tokens.
    // Main enables motion after applying the persisted choice on startup.
    property bool blueAccent: false
    property bool transitionsEnabled: false
    readonly property int sceneMs: reducedMotion ? 140 : 360
    property real rainMix: blueAccent ? 1 : 0
    // Do not start a second hover animation on every palette frame.
    readonly property bool animateControls: transitionsEnabled && !sceneTransition.running
        && !reducedMotion
    Behavior on rainMix {
        enabled: theme.transitionsEnabled
        NumberAnimation {
            id: sceneTransition
            duration: theme.sceneMs
            easing.type: Easing.InOutSine
        }
    }

    function tone(sunset: color, rain: color): color {
        return Qt.tint(sunset, Qt.alpha(rain, rainMix))
    }

    // Warm window light and cool rain share the same semantic roles.
    readonly property color bgTop: tone("#FFFAF5", "#F3FAFF")
    readonly property color bgMid: tone("#FFF1EF", "#E4F0FC")
    readonly property color bgBottom: tone("#F8E5EC", "#D9E5F6")
    readonly property color accent: tone("#E58198", "#6098D4")
    readonly property color text: tone("#412437", "#172F50")
    readonly property color textSecondary: tone("#69495C", "#405B78")
    readonly property color textMuted: tone("#805F6E", "#526986")
    readonly property color cardBg: Qt.rgba(1, 1, 1, 0.84)
    readonly property color divider: tone("#F0D7DD", "#CDDEEE")
    readonly property color dividerSoft: Qt.alpha(divider, 0.74)
    readonly property color success: "#5CC8A1"
    // Darker fill for white-on-danger badges. White on the old pastel danger
    // (#F07A7A) was only about 2.5:1; #C0392B reaches 5.9:1.
    readonly property color dangerText: "#C0392B"
    readonly property color dangerBadge: dangerText
    readonly property color successText: "#226F57"
    readonly property color warningText: "#A35F00"
    readonly property color white: "#FFFFFF"

    // Surfaces / overlays derived from the palette.
    readonly property color titleBarBg: Qt.rgba(1, 1, 1, 0.62)
    readonly property color sidebarBg: Qt.rgba(1, 1, 1, 0.54)
    readonly property color surface: Qt.rgba(1, 1, 1, 0.55)
    readonly property color surfaceStrong: Qt.rgba(1, 1, 1, 0.78)
    readonly property color panelBg: tone("#FFFEFD", "#FCFEFF")
    readonly property color selectedBg: tone("#FDECF0", "#E6F1FF")
    readonly property color dialogBg: tone("#FFF9F7", "#F5FAFF")
    readonly property color accentSoft: tone("#FCE0E6", "#D6E8FC")
    readonly property color neutralHover: Qt.rgba(1, 1, 1, 0.46)
    readonly property color windowBorder: Qt.rgba(58 / 255, 63 / 255, 88 / 255, 0.10)
    readonly property color toastBg: Qt.rgba(27 / 255, 34 / 255, 48 / 255, 0.90)
    readonly property color closeHover: "#E5484D"

    // Filled-button states and the translucent controls drawn over hero art.
    // White text needs at least 4.5:1; the pastel accent is only ~2.1:1, so
    // filled primary buttons use the darker accent family below.
    readonly property color accentStrong: tone("#AB365D", "#285C97")
    readonly property color accentStrongHover: tone("#912B4E", "#1E4C83")
    readonly property color accentStrongPressed: tone("#792242", "#173D70")
    readonly property color accentDisabledFill: Qt.rgba(1, 1, 1, 0.18)
    readonly property color onAccentDisabledText: Qt.rgba(1, 1, 1, 0.62)
    readonly property color onDarkSecondary: Qt.rgba(1, 1, 1, 0.92)
    readonly property color onDarkMuted: Qt.rgba(1, 1, 1, 0.82)
    readonly property color onDarkDisabled: Qt.rgba(1, 1, 1, 0.55)
    readonly property color onDarkFill: Qt.rgba(1, 1, 1, 0.14)
    readonly property color onDarkFillHover: Qt.rgba(1, 1, 1, 0.24)
    readonly property color onDarkBorder: Qt.rgba(1, 1, 1, 0.22)
    readonly property color launchDisabled: "#B3C7CCDA"

    // 8.3 typography. Smiley Sans / Source Han Sans are NOT bundled: their
    // downloads were unavailable, so the app uses the Windows
    // system font below. Documented in assets/CREDITS.md.
    readonly property string fontFamily: "Microsoft YaHei UI"
    readonly property string displayFamily: "Microsoft YaHei UI"
    readonly property int fontHero: 34
    readonly property int fontTitle: 20
    readonly property int fontBody: 14
    readonly property int fontCaption: 12
    readonly property int fontSmall: 11
    readonly property real lineHeight: 1.6

    // 6.1 window layout.
    readonly property int windowDefaultWidth: 1280
    readonly property int windowDefaultHeight: 800
    readonly property int windowMinWidth: 1080
    readonly property int windowMinHeight: 680
    readonly property int titleBarHeight: 48
    readonly property int sidebarWidth: 208
    readonly property int pageMargin: 24
    readonly property int heroMinHeight: 300
    readonly property int heroRatioPercent: 52
    readonly property int libraryHeaderHeight: 34
    readonly property int libraryMinHeight: 310
    readonly property int navItemHeight: 44
    readonly property int cardGap: 16
    readonly property int cardMinWidth: 150
    readonly property int cardMaxWidth: 200
    readonly property int windowRadius: 14

    // 8.4 shape and motion.
    readonly property int radiusCard: 14
    readonly property int radiusButton: 10
    readonly property int radiusDialog: 20
    readonly property int radiusNav: 10
    readonly property int radiusHero: 20
    readonly property int radiusSmall: 8
    // Reduced motion removes hover and position animations, keeping only
    // brief crossfades for page and theme changes.
    readonly property int animMs: reducedMotion ? 160 : 240
    readonly property int hoverMs: reducedMotion ? 0 : 120

    // Artwork assets registered from assets/ with the /assets qrc prefix.
    readonly property string logoEmblem: "qrc:/assets/images/logo-emblem.png"
    readonly property string defaultHero: "qrc:/assets/images/hero-default.webp"
    readonly property string emptyLibraryArt: "qrc:/assets/images/empty-library.webp"
    // The default page follows the accent theme: sunset for sakura pink,
    // rainy blue hour for light blue.
    readonly property url sunsetArt: "qrc:/assets/images/default-page-pink.webp"
    readonly property url rainArt: "qrc:/assets/images/default-page-blue.webp"

    // Six pastel fallback covers. Each game without its own cover picks one
    // deterministically from the FNV-1a hash of its id, so cards keep a stable
    // look across restarts and library reloads.
    readonly property var fallbackCoverPaths: [
        "qrc:/assets/images/cover-fallback-01.webp",
        "qrc:/assets/images/cover-fallback-02.webp",
        "qrc:/assets/images/cover-fallback-03.webp",
        "qrc:/assets/images/cover-fallback-04.webp",
        "qrc:/assets/images/cover-fallback-05.webp",
        "qrc:/assets/images/cover-fallback-06.webp"
    ]

    function fallbackCover(gameId) {
        const text = String(gameId || "")
        let hash = 2166136261
        for (let i = 0; i < text.length; ++i) {
            hash ^= text.charCodeAt(i)
            hash = Math.imul(hash, 16777619)
        }
        const index = (hash >>> 0) % fallbackCoverPaths.length
        return fallbackCoverPaths[index]
    }

    function icon(name) {
        return "qrc:/assets/icons/" + String(name || "") + ".svg"
    }
}
