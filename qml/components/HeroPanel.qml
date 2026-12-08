import QtQuick
import QtQuick.Controls
import ChangYou

// Data-driven hero area. The default page is shown while no game is current;
// previewing or pinning a card swaps in that game's art and metadata.
//
// Crossfade strategy: two async Image layers sit above a colored fallback.
// The incoming layer is loaded while transparent, then fades in as the
// outgoing layer fades out and rises 12px, so there is never a white frame.
Item {
    id: panel

    property int gameCount: 0
    property int favoriteCount: 0
    signal addGameRequested()
    signal moreRequested()
    // Emitted when the current game has no save location yet; Main opens the
    // save-location wizard.
    signal locateSaveRequested(string gameId)
    // Emitted when a missing executable needs repointing; Main opens the
    // properties dialog through the same path as the context-menu entry.
    signal repointRequested(string gameId)

    readonly property string currentId: App.heroGameId
    readonly property bool showingGame: currentId.length > 0
    readonly property bool gameMissing: showingGame
        && details.missing === true
    readonly property string launchNote: showingGame && details.launchNote
        ? String(details.launchNote) : ""

    // gameDetails() is a plain function, not a notifying property. Bump this
    // revision when the controller reports a state change so playtime and
    // last-played text refresh after a session ends.
    property int detailsRevision: 0
    readonly property var details: {
        detailsRevision
        return currentId.length > 0 ? App.gameDetails(currentId) : ({})
    }

    // A real, large wide hero fills the 16:9 band. CoverService also generates
    // a 1280x720 blurred "hero" for every 3:4 cover/exe icon; those stay behind
    // the side card as a dimmed game-derived backdrop.
    readonly property int heroPixelWidth: showingGame
        ? Math.max(0, Number(details.heroWidth) || 0) : 0
    readonly property int heroPixelHeight: showingGame
        ? Math.max(0, Number(details.heroHeight) || 0) : 0
    readonly property int coverPixelWidth: showingGame
        ? Math.max(0, Number(details.coverWidth) || 0) : 0
    readonly property int coverPixelHeight: showingGame
        ? Math.max(0, Number(details.coverHeight) || 0) : 0
    readonly property bool hasHeroArt: showingGame
        && details.heroUrl && String(details.heroUrl).length > 0
    readonly property bool hasCustomHero: hasHeroArt
        && heroPixelWidth >= 1600 && heroPixelHeight >= 900
    readonly property string sideCoverUrl: showingGame
        && details.coverUrl && String(details.coverUrl).length > 0
        ? String(details.coverUrl) : ""
    readonly property bool smallSideCover: coverPixelWidth > 0
        && (coverPixelWidth < 256 || coverPixelHeight < 256)
    readonly property int sideCardWidth: Math.max(150,
        Math.min(210, Math.round(panel.width * 0.20)))
    // Keep the text column clear of the side card at the 1080px minimum.
    readonly property real textColumnWidth: Math.min(620,
        Math.max(260, panel.width - 80
            - (showingGame && !hasCustomHero ? sideCardWidth + 32 : 0)))

    readonly property string imageUrl:
        hasHeroArt ? String(details.heroUrl) : ""

    property string activeImageUrl: ""
    property var frontLayer: imageA

    function showImage(url) {
        if (url === activeImageUrl) return
        activeImageUrl = url

        if (url.length === 0) {
            imageA.opacity = 0
            imageB.opacity = 0
            return
        }

        const incoming = frontLayer === imageA ? imageB : imageA
        const outgoing = frontLayer === imageA ? imageA : imageB

        incoming.source = url
        incoming.opacity = 0
        incoming.y = Theme.reducedMotion ? 0 : 12
        incoming.opacity = 1
        outgoing.opacity = 0

        frontLayer = incoming
        riseAnimation.restart()
    }

    function formatPlaytime(seconds) {
        const total = Math.max(0, Math.floor(Number(seconds) || 0))
        if (total <= 0) return qsTr("尚未游玩")
        const hours = Math.floor(total / 3600)
        const minutes = Math.floor((total % 3600) / 60)
        if (hours > 0) {
            return minutes > 0
                ? qsTr("%1 小时 %2 分").arg(hours).arg(minutes)
                : qsTr("%1 小时").arg(hours)
        }
        if (minutes > 0) return qsTr("%1 分钟").arg(minutes)
        return qsTr("不足 1 分钟")
    }

    function formatLastPlayed(iso) {
        if (!iso) return qsTr("尚未启动")
        const date = new Date(iso)
        if (isNaN(date.getTime())) return String(iso)
        return Qt.formatDateTime(date, "yyyy-MM-dd HH:mm")
    }

    onImageUrlChanged: showImage(imageUrl)
    Component.onCompleted: showImage(imageUrl)

    Connections {
        target: App

        function onSessionRecorded(id, seconds) {
            panel.detailsRevision++
        }

        function onGameRunningChanged(id, running) {
            panel.detailsRevision++
        }

        function onGameAdded(id) {
            panel.detailsRevision++
        }

        function onLibraryChanged() {
            panel.detailsRevision++
        }

        function onGameRemoved(id) {
            panel.detailsRevision++
        }

        function onErrorOccurred(message) {
            panel.detailsRevision++
        }
    }

    NumberAnimation {
        id: riseAnimation
        target: panel.frontLayer
        property: "y"
        // Reduced motion keeps the crossfade but removes the positional rise.
        from: Theme.reducedMotion ? 0 : 12
        to: 0
        duration: Theme.reducedMotion ? 0 : Theme.animMs
        easing.type: Easing.OutCubic
    }

    Rectangle {
        id: surface
        anchors.fill: parent
        radius: Theme.radiusHero
        color: "transparent"
        border.width: 1
        border.color: Theme.dividerSoft
        clip: true

        // ---- Default backdrop ----------------------------------------
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.82) }
                GradientStop {
                    position: 0.55
                    color: Qt.rgba(238 / 255, 245 / 255, 255 / 255, 0.62)
                }
                GradientStop {
                    position: 1.0
                    color: Qt.rgba(232 / 255, 247 / 255, 255 / 255, 0.44)
                }
            }

            Rectangle {
                width: 320
                height: 320
                radius: width / 2
                color: Qt.rgba(1, 143 / 255, 177 / 255, 0.10)
                anchors {
                    right: parent.right
                    top: parent.top
                    rightMargin: -90
                    topMargin: -130
                }
            }

            Rectangle {
                width: 220
                height: 220
                radius: width / 2
                color: Qt.rgba(127 / 255, 183 / 255, 1, 0.10)
                anchors {
                    left: parent.left
                    bottom: parent.bottom
                    leftMargin: -80
                    bottomMargin: -120
                }
            }
        }

        // Default page art: the twilight floating library is used full-bleed
        // here (with open sky on the left for the headline), so the 2000x1200
        // asset is a real page background instead of a duplicated inset. The
        // gradient above stays as the no-flash base while it decodes.
        RoundedImage {
            id: defaultBackdrop
            anchors.fill: parent
            asynchronous: true
            cache: true
            fillMode: Image.PreserveAspectCrop
            smooth: true
            radius: Theme.radiusHero
            source: Theme.defaultPageArt
            // Decode at ~2x the on-screen width instead of the full 2000px
            // source on small windows; the full-resolution hero above keeps
            // its original pixels.
            sourceWidth: Math.min(2000,
                Math.max(800, Math.round(width * 2)))
            opacity: panel.showingGame ? 0.0 : 0.94
            visible: opacity > 0.01

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }
        }

        // Light scrim: keeps the dark headline readable over the left art
        // while leaving the right-hand library pavilion visible.
        Rectangle {
            id: defaultScrim
            anchors.fill: parent
            opacity: panel.showingGame ? 0 : 1
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }

            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop {
                    position: 0.0
                    color: Qt.rgba(255 / 255, 247 / 255, 251 / 255, 0.86)
                }
                GradientStop {
                    position: 0.42
                    color: Qt.rgba(238 / 255, 245 / 255, 1, 0.46)
                }
                GradientStop {
                    position: 0.68
                    color: Qt.rgba(232 / 255, 247 / 255, 1, 0.0)
                }
            }
        }

        // ---- Game backdrop / art -------------------------------------
        Rectangle {
            id: gameBackdrop
            anchors.fill: parent
            radius: Theme.radiusHero
            opacity: panel.showingGame ? 1 : 0
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }

            gradient: Gradient {
                GradientStop { position: 0.0; color: "#55618F" }
                GradientStop { position: 0.52; color: "#6D5C93" }
                GradientStop { position: 1.0; color: "#3E486E" }
            }

            // The art comes from imageA/imageB (the game's hero image) or the
            // gradient above. No unrelated default art is used for games.

            Rectangle {
                width: 360
                height: 360
                radius: width / 2
                color: Qt.rgba(1, 143 / 255, 177 / 255, 0.16)
                anchors {
                    right: parent.right
                    top: parent.top
                    rightMargin: -110
                    topMargin: -150
                }
            }

            Rectangle {
                width: 280
                height: 280
                radius: width / 2
                color: Qt.rgba(201 / 255, 184 / 255, 1, 0.14)
                anchors {
                    left: parent.left
                    bottom: parent.bottom
                    leftMargin: -100
                    bottomMargin: -140
                }
            }
        }

        RoundedImage {
            id: imageA
            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            radius: Theme.radiusHero
            opacity: 0
            y: 0
            visible: opacity > 0.01

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }
        }

        RoundedImage {
            id: imageB
            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            radius: Theme.radiusHero
            opacity: 0
            y: 0
            visible: opacity > 0.01

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }
        }

        // Dark scrim: dense on the left for white text, lighter on the right
        // so the cover art stays visible.
        Rectangle {
            anchors.fill: parent
            opacity: panel.showingGame ? 1 : 0
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }

            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop {
                    position: 0.0
                    color: panel.hasCustomHero ? "#D9101828" : "#F2101828"
                }
                GradientStop {
                    position: 0.55
                    color: panel.hasCustomHero ? "#66101828" : "#B3101828"
                }
                GradientStop {
                    position: 1.0
                    color: panel.hasCustomHero ? "#33101828" : "#66101828"
                }
            }
        }

        // 3:4 cover card for games without a custom 16:9 hero. Preserves the
        // cover composition instead of stretching it into the backdrop.
        Rectangle {
            id: sideCoverCard

            anchors {
                right: parent.right
                rightMargin: 40
                verticalCenter: parent.verticalCenter
            }
            width: panel.sideCardWidth
            height: Math.round(width * 4 / 3)
            radius: Theme.radiusCard
            color: Theme.surface
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.35)
            clip: true
            opacity: panel.showingGame && !panel.hasCustomHero ? 1 : 0
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }

            GameCover {
                anchors.fill: parent
                // Do not decode the cover while the card is hidden behind a
                // custom hero.
                source: panel.showingGame && !panel.hasCustomHero
                    ? panel.sideCoverUrl : ""
                smallCover: panel.smallSideCover
                gameName: panel.showingGame ? String(panel.details.name) : ""
                showName: true
                radius: Theme.radiusCard
            }

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: Math.round(parent.height * 0.28)
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00000000" }
                    GradientStop { position: 1.0; color: "#66101828" }
                }
            }
        }

        // ---- Default page --------------------------------------------
        Item {
            id: defaultPage
            anchors.fill: parent
            opacity: panel.showingGame ? 0 : 1
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }

            Column {
                anchors {
                    left: parent.left
                    leftMargin: 40
                    verticalCenter: parent.verticalCenter
                }
                spacing: 10

                Text {
                    text: qsTr("欢迎回来")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    font.letterSpacing: 2
                }

                Text {
                    width: Math.min(560, surface.width * 0.64)
                    text: qsTr("把喜欢的游戏，收进一个轻盈的书架")
                    color: Theme.text
                    font.family: Theme.displayFamily
                    font.pixelSize: surface.width < 900 ? 30 : Theme.fontHero
                    font.bold: true
                    wrapMode: Text.Wrap
                    lineHeight: Theme.lineHeight
                    lineHeightMode: Text.ProportionalHeight
                }

                Text {
                    width: Math.min(560, surface.width * 0.64)
                    text: panel.gameCount > 0
                        ? qsTr("共 %1 款游戏 · 收藏 %2 款 · 拖入 exe 或文件夹即可添加")
                            .arg(panel.gameCount).arg(panel.favoriteCount)
                        : qsTr("还没有游戏 · 添加第一款，或把 exe / 文件夹拖进来")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.Wrap
                }

                Button {
                    id: heroAddButton
                    text: qsTr("添加游戏")
                    implicitWidth: 124
                    implicitHeight: 40
                    padding: 0
                    onClicked: panel.addGameRequested()

                    contentItem: Text {
                        text: heroAddButton.text
                        color: Theme.white
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    background: Rectangle {
                        radius: Theme.radiusButton
                        color: heroAddButton.down
                            ? Theme.accentStrongPressed
                            : (heroAddButton.hovered
                                ? Theme.accentStrongHover : Theme.accentStrong)

                        Behavior on color {
                            ColorAnimation {
                                duration: Theme.hoverMs
                                easing.type: Easing.OutCubic
                            }
                        }
                    }
                }
            }

            // Collection summary sits on the page art itself now that the
            // default-page image is a full-bleed background. The total count
            // is the whole library; favorites are reported separately.
            Rectangle {
                id: statsCard

                width: 206
                height: 92
                radius: Theme.radiusCard
                anchors {
                    right: parent.right
                    rightMargin: 36
                    bottom: parent.bottom
                    bottomMargin: 24
                }
                color: Qt.rgba(1, 1, 1, 0.86)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.72)

                Row {
                    anchors {
                        left: parent.left
                        leftMargin: 16
                        verticalCenter: parent.verticalCenter
                    }
                    spacing: 10

                    AppIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.accentStrong
                        iconSize: 26
                        name: "gamepad-2"
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 0

                        Row {
                            spacing: 4

                            Text {
                                text: panel.gameCount
                                color: Theme.accentStrong
                                font.family: Theme.displayFamily
                                font.pixelSize: 28
                                font.bold: true
                            }

                            Text {
                                anchors.bottom: parent.bottom
                                text: qsTr("款游戏")
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                            }
                        }

                        Text {
                            text: qsTr("已收藏 %1 款").arg(panel.favoriteCount)
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontCaption
                        }
                    }
                }
            }
        }

        // ---- Current game page ---------------------------------------
        Item {
            id: gamePage
            anchors.fill: parent
            opacity: panel.showingGame ? 1 : 0
            visible: opacity > 0

            Behavior on opacity {
                NumberAnimation {
                    duration: Theme.animMs
                    easing.type: Easing.OutCubic
                }
            }

            Column {
                anchors {
                    left: parent.left
                    leftMargin: 40
                    right: parent.right
                    rightMargin: 40
                    verticalCenter: parent.verticalCenter
                }
                spacing: 12

                Text {
                    width: panel.textColumnWidth
                    text: panel.details.name
                        ? String(panel.details.name)
                        : qsTr("未命名游戏")
                    color: Theme.white
                    font.family: Theme.displayFamily
                    font.pixelSize: surface.width < 900 ? 30 : 36
                    font.bold: true
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Text {
                    width: panel.textColumnWidth
                    text: qsTr("累计游玩 %1 · 最近启动 %2")
                        .arg(panel.formatPlaytime(panel.details.playtimeSeconds))
                        .arg(panel.formatLastPlayed(panel.details.lastPlayedAt))
                    color: Theme.onDarkMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    elide: Text.ElideRight
                }

                // Read-only compatibility/error reason. A missing executable
                // replaces 启动 with 重新定位; launchNote alone leaves the launch
                // button usable, matching the "does not block normal launch"
                // contract in the design.
                Text {
                    width: panel.textColumnWidth
                    visible: panel.gameMissing || panel.launchNote.length > 0
                    text: panel.gameMissing
                        ? qsTr("路径失效：可执行文件不存在，请重新定位后再启动。")
                        : panel.launchNote
                    color: "#FFE1C2"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }

                Row {
                    spacing: 10

                    Button {
                        id: heroLaunchButton
                        implicitWidth: 118
                        implicitHeight: 42
                        padding: 0
                        text: panel.gameMissing
                            ? qsTr("重新定位")
                            : (panel.details.running ? qsTr("运行中") : qsTr("启动"))
                        enabled: panel.currentId.length > 0
                            && (panel.gameMissing || !panel.details.running)
                        onClicked: {
                            if (panel.gameMissing) {
                                panel.repointRequested(panel.currentId)
                            } else {
                                App.launchGame(panel.currentId)
                            }
                        }

                        contentItem: Text {
                            text: heroLaunchButton.text
                            color: heroLaunchButton.enabled
                                ? Theme.white
                                : Theme.onAccentDisabledText
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        background: Rectangle {
                            radius: Theme.radiusButton
                            color: !heroLaunchButton.enabled
                                ? Theme.accentDisabledFill
                                : (heroLaunchButton.down
                                    ? Theme.accentStrongPressed
                                    : (heroLaunchButton.hovered
                                        ? Theme.accentStrongHover : Theme.accentStrong))

                            Behavior on color {
                                ColorAnimation { duration: Theme.hoverMs }
                            }
                        }
                    }

                    // Opening the save folder requires a located path. Without
                    // one the same button starts the save-location wizard.
                    Button {
                        id: heroSaveButton
                        implicitWidth: 118
                        implicitHeight: 42
                        padding: 0
                        readonly property bool hasSavePaths:
                            panel.details.savePaths !== undefined
                            && panel.details.savePaths.length > 0
                        text: hasSavePaths ? qsTr("打开存档") : qsTr("定位存档")
                        enabled: panel.currentId.length > 0
                        onClicked: {
                            if (hasSavePaths) {
                                App.openSaveFolder(panel.currentId)
                            } else {
                                panel.locateSaveRequested(panel.currentId)
                            }
                        }

                        contentItem: Text {
                            text: heroSaveButton.text
                            color: heroSaveButton.enabled
                                ? Theme.onDarkSecondary
                                : Theme.onDarkDisabled
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        background: Rectangle {
                            radius: Theme.radiusButton
                            color: heroSaveButton.enabled
                                && heroSaveButton.hovered
                                ? Theme.onDarkFillHover
                                : Theme.onDarkFill
                            border.width: 1
                            border.color: Theme.onDarkBorder

                            Behavior on color {
                                ColorAnimation { duration: Theme.hoverMs }
                            }
                        }
                    }

                    Button {
                        id: moreButton
                        implicitWidth: 96
                        implicitHeight: 42
                        padding: 0
                        text: qsTr("更多")
                        onClicked: panel.moreRequested()

                        contentItem: Text {
                            text: moreButton.text
                            color: Theme.onDarkSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        background: Rectangle {
                            radius: Theme.radiusButton
                            color: moreButton.hovered
                                ? Theme.onDarkFillHover
                                : Theme.onDarkFill
                            border.width: 1
                            border.color: Theme.onDarkBorder

                            Behavior on color {
                                ColorAnimation { duration: Theme.hoverMs }
                            }
                        }
                    }
                }
            }
        }
    }
}
