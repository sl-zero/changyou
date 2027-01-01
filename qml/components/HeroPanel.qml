import QtQuick
import QtQuick.Controls
import ChangYou

// Data-driven hero area. The default page is shown while no game is current;
// previewing or pinning a card swaps in that game's art and metadata.
//
// Keep the outgoing artwork until the requested game image is ready. The
// two theme illustrations are independent of these per-game image buffers.
Item {
    id: panel

    property int gameCount: 0
    property int favoriteCount: 0
    signal moreRequested(real sceneX, real sceneY)
    // Emitted when the current game has no save location yet; Main opens the
    // save-location wizard.
    signal locateSaveRequested(string gameId)
    // Emitted when a missing executable needs repointing; Main opens the
    // properties dialog through the same path as the context-menu entry.
    signal repointRequested(string gameId)

    readonly property string currentId: App.heroGameId
    readonly property bool showingGame: currentId.length > 0
    // Keep the outgoing text and cover while the page fades. The actual
    // action target is always currentId, never the previous display record.
    property var details: ({})
    readonly property bool gameMissing: details.missing === true
    readonly property string launchNote: details.launchNote
        ? String(details.launchNote) : ""

    function refreshDetails() {
        if (currentId.length > 0) details = App.gameDetails(currentId)
    }

    // A real, large wide hero fills the 16:9 band. CoverService also generates
    // a 1280x720 blurred "hero" for every 3:4 cover/exe icon; those stay behind
    // the side card as a dimmed game-derived backdrop.
    readonly property int heroPixelWidth: Math.max(0, Number(details.heroWidth) || 0)
    readonly property int heroPixelHeight: Math.max(0, Number(details.heroHeight) || 0)
    readonly property int coverPixelWidth: Math.max(0, Number(details.coverWidth) || 0)
    readonly property int coverPixelHeight: Math.max(0, Number(details.coverHeight) || 0)
    readonly property bool hasHeroArt: Boolean(details.heroUrl)
    readonly property bool hasCustomHero: hasHeroArt
        && heroPixelWidth >= 1600 && heroPixelHeight >= 900
    readonly property string sideCoverUrl: details.coverUrl ? String(details.coverUrl) : ""
    readonly property bool smallSideCover: coverPixelWidth > 0
        && (coverPixelWidth < 256 || coverPixelHeight < 256)
    readonly property int sideCardWidth: Math.max(150,
        Math.min(210, Math.round(panel.width * 0.20)))
    // Keep the text column clear of the side card at the 1080px minimum.
    readonly property real textColumnWidth: Math.min(620,
        Math.max(260, panel.width - 80
            - (!hasCustomHero ? sideCardWidth + 32 : 0)))

    readonly property string imageUrl:
        showingGame && hasHeroArt ? String(details.heroUrl) : ""

    property var frontLayer: imageA
    property var pendingLayer: null

    function showImage(url) {
        pendingLayer = null
        if (!url) {
            imageA.opacity = 0
            imageB.opacity = 0
            return
        }

        // A fast A -> B -> A move may return to the still-visible layer
        // before B decodes. Its delayed completion must not replace A.
        if (String(frontLayer.source) === url && frontLayer.status === Image.Ready) {
            frontLayer.opacity = 1
            return
        }

        const incoming = frontLayer === imageA ? imageB : imageA
        pendingLayer = incoming
        incoming.source = url
        presentImage(incoming) // A cached image may already be ready.
    }

    function presentImage(layer) {
        if (layer !== pendingLayer) return
        if (layer.status === Image.Error) {
            pendingLayer = null
            imageA.opacity = 0
            imageB.opacity = 0
            return
        }
        if (layer.status !== Image.Ready) return
        pendingLayer = null
        riseAnimation.stop()
        frontLayer.opacity = 0
        frontLayer = layer
        layer.opacity = 1
        riseAnimation.start()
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

    onCurrentIdChanged: refreshDetails()
    onImageUrlChanged: showImage(imageUrl)
    Component.onCompleted: refreshDetails()

    Connections {
        target: App
        function onSessionRecorded(id, seconds) {
            if (id === panel.currentId) panel.refreshDetails()
        }
        function onGameRunningChanged(id, running) {
            if (id === panel.currentId) panel.refreshDetails()
        }
        function onLibraryChanged() { panel.refreshDetails() }
        function onErrorOccurred(message) { panel.refreshDetails() }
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

        // Match the palette while the full-bleed illustration decodes.
        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusHero
            color: Theme.bgMid
        }

        // The two local illustrations have stable sources. Only fade the
        // upper layer: the lower one stays opaque until fully covered, even
        // when the user reverses direction before the transition ends.
        Item {
            id: defaultBackdrop
            anchors.fill: parent
            visible: gameBackdrop.opacity < 1

            component SceneArt: RoundedImage {
                readonly property bool ready: status === Image.Ready
                anchors.fill: parent
                asynchronous: true
                cache: true
                fillMode: Image.PreserveAspectCrop
                smooth: true
                radius: Theme.radiusHero
            }

            SceneArt {
                id: sunset
                objectName: "scene-sunset"
                source: Theme.sunsetArt
                visible: rain.opacity < 1
            }

            SceneArt {
                id: rain
                objectName: "scene-rain"
                source: Theme.rainArt
                // Keep whichever illustration finished loading first until
                // the requested one is available. Resizes do not re-decode.
                opacity: ready && (Theme.blueAccent || !sunset.ready) ? 1 : 0
                visible: opacity > 0
                Behavior on opacity {
                    enabled: sunset.ready && rain.ready
                    NumberAnimation { duration: Theme.sceneMs; easing.type: Easing.InOutSine }
                }
            }

            Rectangle {
                anchors.fill: parent
                radius: Theme.radiusHero
                color: Qt.alpha(Theme.bgMid, 0.06)
            }
        }

        // Keep the right side clear for the character and window.
        Rectangle {
            id: defaultScrim
            radius: Theme.radiusHero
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
                    color: Qt.alpha(Theme.bgTop, 0.97)
                }
                GradientStop {
                    position: 0.31
                    color: Qt.alpha(Theme.bgMid, 0.82)
                }
                GradientStop {
                    position: 0.62
                    color: Qt.alpha(Theme.bgMid, 0)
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
                    rightMargin: Theme.radiusHero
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
                    leftMargin: Theme.radiusHero
                    bottomMargin: -140
                }
            }
        }

        RoundedImage {
            id: imageA
            width: parent.width
            height: parent.height
            onStatusChanged: panel.presentImage(this)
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
            width: parent.width
            height: parent.height
            onStatusChanged: panel.presentImage(this)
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
                source: !panel.hasCustomHero ? panel.sideCoverUrl : ""
                smallCover: panel.smallSideCover
                gameName: panel.details.name ? String(panel.details.name) : ""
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
                bottomLeftRadius: Theme.radiusCard
                bottomRightRadius: Theme.radiusCard
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00000000" }
                    GradientStop { position: 1.0; color: "#66101828" }
                }
            }
        }

        // ---- Default page --------------------------------------------
        Item {
            id: defaultPage
            enabled: !panel.showingGame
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
                spacing: 14

                Row {
                    spacing: 10
                    SceneMark {}
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: Theme.rainMix >= 0.5 ? "RAINY  HOUR" : "AFTERGLOW"
                        color: Theme.accentStrong
                        font.family: "Segoe UI"
                        font.bold: true
                        font.pixelSize: Theme.fontCaption
                        font.letterSpacing: 2.5
                    }
                }

                Text {
                    text: panel.gameCount ? qsTr("今天，想玩什么？") : qsTr("故事从这里开始")
                    font.family: Theme.displayFamily
                    font.pixelSize: Math.min(42, Math.floor(surface.width * 0.037))
                    font.bold: true
                    color: Theme.text
                }

                Text {
                    text: panel.gameCount
                          ? qsTr("已收录 %1 款游戏，收藏了 %2 款").arg(panel.gameCount).arg(panel.favoriteCount)
                          : qsTr("把喜欢的游戏，收进自己的游戏库。")
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                }

                Item { width: 1; height: 2 }
                Rectangle {
                    width: 202
                    height: 42
                    radius: height / 2
                    color: Qt.alpha(Theme.dialogBg, 0.92)
                    border.color: Theme.white

                    Row {
                        anchors.centerIn: parent
                        Repeater {
                            model: [qsTr("樱色晚霞"), qsTr("雨幕蓝调")]
                            delegate: Button {
                                id: sceneButton
                                objectName: index === 1 ? "theme-rain" : "theme-sunset"
                                required property int index
                                required property string modelData
                                readonly property bool activeScene: Theme.blueAccent === (index === 1)
                                width: 97
                                height: 34
                                text: modelData
                                Accessible.checkable: true
                                Accessible.checked: activeScene
                                onClicked: App.setBlueAccent(index === 1)
                                background: Rectangle {
                                    radius: height / 2
                                    color: sceneButton.activeScene ? Theme.accentStrong
                                         : sceneButton.hovered ? Theme.accentSoft : "transparent"
                                    border.width: sceneButton.visualFocus ? 2 : 0
                                    border.color: Theme.text
                                }
                                contentItem: Text {
                                    text: sceneButton.text
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    color: sceneButton.activeScene ? Theme.white : Theme.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    font.bold: sceneButton.activeScene
                                }
                            }
                        }
                    }
                }
            }
        }

        // ---- Current game page ---------------------------------------
        Item {
            id: gamePage
            enabled: panel.showingGame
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

                HintText {
                    objectName: "heroGameTitle"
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
                HintText {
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
                        objectName: "hero-launch"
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
                                enabled: Theme.animateControls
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
                                enabled: Theme.animateControls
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
                        onClicked: {
                            const pos = mapToItem(null, 0, height + 6)
                            panel.moreRequested(pos.x, pos.y)
                        }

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
                                enabled: Theme.animateControls
                                ColorAnimation { duration: Theme.hoverMs }
                            }
                        }
                    }
                }
            }
        }
    }
}
