pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import ChangYou

// Responsive 3:4 cover grid for the game library.
Item {
    id: root

    readonly property alias count: view.count

    // Forwarded from the cards; Main positions and opens the context menu.
    signal contextMenuRequested(string gameId, real sceneX, real sceneY)
    // Forwarded from the card's hover/pin properties button.
    signal propertiesRequested(string gameId)
    // Emitted by the empty-library illustration CTA.
    signal addGameRequested()

    // Last row moved to with the arrow keys; -1 means "not navigated yet".
    property int keyboardIndex: -1
    property point pointerAtNavigation
    property string contextGameId: ""

    // A hover preview alone must never turn Enter or Space into a launch.
    readonly property string keyboardTarget: App.pinnedGameId.length > 0
        ? App.pinnedGameId : (keyboardIndex >= 0 ? App.heroGameId : "")

    function launchSelection() {
        // A pin can remain in the hero while hidden by the current filter.
        if (keyboardTarget.length > 0 && indexOfGame(keyboardTarget) >= 0)
            App.launchGame(keyboardTarget)
    }

    readonly property int gap: height < 220 ? 10 : Theme.cardGap
    readonly property int minCardWidth: Theme.cardMinWidth
    readonly property int maxCardWidth: Theme.cardMaxWidth

    // GridView fits cells into width - leftMargin - rightMargin. Keep the
    // right margin at zero and let the trailing gap inside each cell supply
    // the visual right margin, so the computed columns always pack exactly.
    readonly property real availableWidth: Math.max(0, width - gap)
    readonly property int columns: Math.max(1,
        Math.floor(availableWidth / (minCardWidth + gap)))
    // Floor to whole pixels: GridView derives its own column count by dividing
    // the viewport by cellWidth, and a fractional quotient can make the last
    // computed column overflow by a rounding error and get dropped.
    readonly property int cellWidth: Math.floor(availableWidth / columns)
    readonly property real cardWidth: Math.min(maxCardWidth,
        Math.max(minCardWidth, cellWidth - gap))

    // A very short work area still needs a complete first row, including
    // the title and launch action. Tall layouts retain the 3:4 cover ratio.
    readonly property int cardHeight: Math.min(Math.round(cardWidth * 4 / 3),
                                               Math.max(160, height - 2 * gap))

    // Keep the newly added card visible. The current/pinned visual state
    // itself comes from App.heroGameId rather than a second selection variable.
    function selectGame(id) {
        const row = indexOfGame(id)
        if (row >= 0) {
            view.positionViewAtIndex(row, GridView.Contain)
        } else {
            view.positionViewAtEnd()
        }
    }

    function indexOfGame(id) {
        return App.gameModel.indexOfGame(id)
    }

    // Arrow-key navigation: preview the newly focused card in the hero.
    // dx/dy are in grid cells; vertical moves jump by one row.
    function moveFocus(dx, dy) {
        if (view.count === 0) return

        // A pending mouse-leave must not snap the hero back while the user is
        // navigating with the keyboard.
        leaveTimer.stop()
        previewTimer.stop()

        pointerAtNavigation = gridPointer.point.scenePosition
        if (keyboardIndex < 0 || keyboardIndex >= view.count
                || App.gameModel.gameIdAt(keyboardIndex) !== App.heroGameId) {
            const current = indexOfGame(App.heroGameId)
            keyboardIndex = current >= 0 ? current : 0
        }

        const next = keyboardIndex + dx + dy * root.columns
        keyboardIndex = Math.max(0, Math.min(view.count - 1, next))

        const id = App.gameModel.gameIdAt(keyboardIndex)
        if (id.length > 0) {
            App.previewGame(id)
            view.positionViewAtIndex(keyboardIndex, GridView.Contain)
        }
    }

    // One owner for both delays. A card exit includes gaps and unused cells
    // inside the viewport, where a grid-wide HoverHandler would stay active.
    property GameCard hoveredCard: null
    readonly property string hoveredId: hoveredCard ? hoveredCard.gameId : ""

    // While the menu owns the pointer, keep its target on the hero without
    // changing the user's actual pin.
    onContextGameIdChanged: {
        previewTimer.stop()
        leaveTimer.stop()
        if (contextGameId.length > 0) App.previewGame(contextGameId)
        else App.leaveLibrary()
    }

    // Scrolling can move delegates under a stationary mouse. Observe the
    // pointer on the viewport, which stays still during keyboard navigation.
    HoverHandler {
        id: gridPointer
        blocking: false
        onPointChanged: {
            if (root.keyboardIndex >= 0 && point.scenePosition !== root.pointerAtNavigation)
                root.resumeHover()
        }
        onHoveredChanged: {
            if (root.keyboardIndex >= 0) root.resumeHover()
        }
    }

    function resumeHover() {
        keyboardIndex = -1
        scheduleHover()
    }

    onHoveredIdChanged: scheduleHover()

    function scheduleHover() {
        if (contextGameId.length > 0 || keyboardIndex >= 0) return
        previewTimer.stop()
        if (hoveredId.length > 0) {
            leaveTimer.stop()
            previewTimer.start()
        } else {
            leaveTimer.restart()
        }
    }

    Timer {
        id: previewTimer
        interval: 180
        onTriggered: {
            if (root.hoveredCard && root.hoveredCard.pointerInside
                    && root.hoveredId !== App.heroGameId) {
                App.previewGame(root.hoveredId)
            }
        }
    }

    Timer {
        id: leaveTimer
        interval: 250
        onTriggered: App.leaveLibrary()
    }

    function cancelPreview() {
        hoveredCard = null
        previewTimer.stop()
        leaveTimer.stop()
        keyboardIndex = -1
    }

    Connections {
        target: view.model
        function onModelAboutToBeReset() {
            root.cancelPreview()
            App.leaveLibrary()
        }
    }

    GridView {
        id: view
        anchors.fill: parent
        clip: true
        model: App.gameModel
        cellWidth: root.cellWidth
        cellHeight: root.cardHeight + root.gap
        leftMargin: root.gap
        rightMargin: 0
        topMargin: root.gap
        bottomMargin: 24
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: 2500

        ScrollBar.vertical: SoftScrollBar {
            policy: view.count ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
        }

        delegate: GameCard {
            id: tile
            onPointerInsideChanged: {
                if (pointerInside) root.hoveredCard = tile
                else if (root.hoveredCard === tile) root.hoveredCard = null
            }
            width: root.cardWidth
            height: root.cardHeight
            selected: App.heroGameId === tile.gameId
            onContextMenuRequested: (gameId, sceneX, sceneY) =>
                root.contextMenuRequested(gameId, sceneX, sceneY)
            onPropertiesRequested: (gameId) =>
                root.propertiesRequested(gameId)
        }

        // Clicking the empty space between cards returns the hero to the
        // default page. Card taps are handled by the delegate; indexAt()
        // protects against a parent handler also seeing a card click.
        TapHandler {
            acceptedButtons: Qt.LeftButton
            onSingleTapped: (eventPoint) => {
                if (view.indexAt(eventPoint.position.x,
                                 eventPoint.position.y) < 0) {
                    App.clearPin()
                }
            }
        }
    }

    // Empty states. The illustration is reserved for a genuinely empty
    // library; a zero-result search or an empty 收藏/最近 view gets its own
    // copy and an action that fixes the filter instead of a false "add your
    // first game" CTA.
    readonly property string trimmedSearch: App.searchText.trim()
    readonly property string emptyKind: App.totalGameCount === 0
        ? "library"
        : (trimmedSearch.length > 0
            ? "search"
            : (App.viewMode === "favorites"
                ? "favorites"
                : (App.viewMode === "recent" ? "recent" : "filtered")))

    readonly property string emptyTitle: {
        if (emptyKind === "search") return qsTr("没有匹配的游戏")
        if (emptyKind === "favorites") return qsTr("还没有收藏")
        if (emptyKind === "recent") return qsTr("还没有游玩记录")
        return qsTr("这个视图没有游戏")
    }
    readonly property string emptyCopy: {
        if (emptyKind === "search") {
            return qsTr("换个关键词试试，或清空搜索查看当前列表。")
        }
        if (emptyKind === "favorites") {
            return qsTr("在游戏属性中勾选「收藏」，收藏的游戏会出现在这里。")
        }
        if (emptyKind === "recent") {
            return qsTr("启动任意游戏后，最近游玩的记录会出现在这里。")
        }
        return qsTr("请尝试清空搜索条件。")
    }
    readonly property string emptyIcon: {
        if (emptyKind === "search") return "search"
        if (emptyKind === "favorites") return "heart"
        if (emptyKind === "recent") return "clock"
        return "library"
    }
    readonly property string emptyActionText: {
        if (emptyKind === "search" || emptyKind === "filtered") {
            return qsTr("清空搜索")
        }
        return qsTr("浏览全部游戏")
    }

    function runEmptyAction() {
        if (emptyKind === "favorites" || emptyKind === "recent") {
            App.setViewMode("all")
        } else {
            App.setSearchText("")
        }
    }

    Item {
        id: emptyState
        anchors.fill: parent
        opacity: view.count === 0 ? 1 : 0
        visible: opacity > 0
        enabled: view.count === 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.animMs
                easing.type: Easing.OutCubic
            }
        }

        // ---- Empty library: illustration + drop instructions --------------------
        Rectangle {
            visible: root.emptyKind === "library"
            anchors.centerIn: parent
            width: Math.min(560, parent.width - 32)
            height: 168
            radius: Theme.radiusCard
            color: Theme.surfaceStrong
            border.width: 1
            border.color: Theme.dividerSoft

            SceneMark {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 10
                width: 76
                height: 76
                ink: Theme.accent
                opacity: 0.18
                rotation: rain ? 0 : 18
            }

            Row {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 16

                RoundedImage {
                    width: 210
                    height: parent.height
                    asynchronous: true
                    cache: true
                    fillMode: Image.PreserveAspectCrop
                    smooth: true
                    radius: Theme.radiusSmall
                    source: Theme.emptyLibraryArt
                    sourceWidth: 420
                    sourceHeight: 336
                }

                Column {
                    width: parent.width - 210 - 16
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 12

                    Text {
                        text: qsTr("拖入你的第一款游戏")
                        color: Theme.text
                        font.family: Theme.displayFamily
                        font.pixelSize: 18
                        font.bold: true
                    }

                    Text {
                        width: parent.width
                        text: qsTr("把游戏的 .exe 文件或文件夹拖进窗口。")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        wrapMode: Text.Wrap
                    }

                    SoftButton {
                        objectName: "empty-add"
                        text: qsTr("添加游戏")
                        highlighted: true
                        onClicked: root.addGameRequested()
                    }
                }
            }
        }

        // ---- Filtered empty: no matches / no favorites / no recent ----
        Rectangle {
            visible: root.emptyKind !== "library"
            anchors.centerIn: parent
            width: Math.min(520, parent.width - 32)
            height: filteredContent.implicitHeight + 40
            radius: Theme.radiusCard
            color: Theme.surfaceStrong
            border.width: 1
            border.color: Theme.dividerSoft

            Column {
                id: filteredContent
                anchors.centerIn: parent
                width: parent.width - 48
                spacing: 10

                Rectangle {
                    width: 48
                    height: 48
                    radius: 24
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: Theme.accentSoft

                    AppIcon {
                        anchors.centerIn: parent
                        color: Theme.accentStrong
                        iconSize: 24
                        name: root.emptyIcon
                    }
                }

                Text {
                    width: parent.width
                    text: root.emptyTitle
                    color: Theme.text
                    font.family: Theme.displayFamily
                    font.pixelSize: 18
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                }

                Text {
                    width: parent.width
                    text: root.emptyCopy
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                }

                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10

                    SoftButton {
                        objectName: "empty-filter"
                        text: root.emptyActionText
                        highlighted: true
                        onClicked: root.runEmptyAction()
                    }

                    SoftButton {
                        text: qsTr("添加游戏")
                        onClicked: root.addGameRequested()
                    }
                }
            }
        }
    }
}
