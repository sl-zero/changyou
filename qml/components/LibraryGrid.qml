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

    readonly property int gap: Theme.cardGap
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
        for (var row = 0; row < view.count; ++row) {
            if (App.gameModel.gameIdAt(row) === id) return row
        }
        return -1
    }

    // Arrow-key navigation: preview the newly focused card in the hero.
    // dx/dy are in grid cells; vertical moves jump by one row.
    function moveFocus(dx, dy) {
        if (view.count === 0) return

        // A pending mouse-leave must not snap the hero back while the user is
        // navigating with the keyboard.
        leaveTimer.stop()

        if (keyboardIndex < 0 || keyboardIndex >= view.count) {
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

    // One shared 250ms leave timer for the whole library. Per-card timers would
    // flicker while the pointer crosses the gaps between cards.
    Timer {
        id: leaveTimer
        interval: 250
        repeat: false
        onTriggered: App.leaveLibrary()
    }

    HoverHandler {
        id: libraryHover

        onHoveredChanged: {
            if (libraryHover.hovered) {
                leaveTimer.stop()
            } else {
                leaveTimer.restart()
            }
        }
    }

    GridView {
        id: view
        anchors.fill: parent
        clip: true
        model: App.gameModel
        cellWidth: root.cellWidth
        cellHeight: Math.round(root.cardWidth * 4 / 3) + root.gap
        leftMargin: root.gap
        rightMargin: 0
        topMargin: root.gap
        bottomMargin: 24
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: 2500

        ScrollBar.vertical: SoftScrollBar {
            policy: ScrollBar.AsNeeded
        }

        delegate: GameCard {
            width: root.cardWidth
            height: Math.round(root.cardWidth * 4 / 3)
            gameId: model.gameId
            selected: App.heroGameId === model.gameId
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
            return qsTr("没有找到与「%1」匹配的游戏。换个关键词，或清空搜索查看全部游戏。")
                .arg(trimmedSearch)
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

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.animMs
                easing.type: Easing.OutCubic
            }
        }

        // ---- Empty library: illustration + add CTA --------------------
        Rectangle {
            visible: root.emptyKind === "library"
            anchors.centerIn: parent
            width: Math.min(560, parent.width - 32)
            height: 168
            radius: Theme.radiusCard
            color: Theme.surfaceStrong
            border.width: 1
            border.color: Theme.dividerSoft

            Row {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 16

                Rectangle {
                    width: 210
                    height: parent.height
                    radius: Theme.radiusSmall
                    clip: true
                    color: Theme.surface

                    Image {
                        anchors.fill: parent
                        asynchronous: true
                        cache: true
                        fillMode: Image.PreserveAspectCrop
                        smooth: true
                        source: Theme.emptyLibraryArt
                        sourceSize.width: 420
                        sourceSize.height: 336
                    }
                }

                Column {
                    width: parent.width - 210 - 16
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    Text {
                        text: qsTr("书架还是空的")
                        color: Theme.text
                        font.family: Theme.displayFamily
                        font.pixelSize: 18
                        font.bold: true
                    }

                    Text {
                        width: parent.width
                        text: qsTr("添加第一款游戏，或把 exe / 文件夹拖进窗口。")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        wrapMode: Text.Wrap
                    }

                    Button {
                        id: emptyAddButton
                        implicitWidth: 116
                        implicitHeight: 32
                        padding: 0
                        text: qsTr("添加游戏")
                        onClicked: root.addGameRequested()

                        contentItem: Row {
                            anchors.centerIn: parent
                            spacing: 6

                            AppIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.white
                                iconSize: 14
                                name: "plus"
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: emptyAddButton.text
                                color: Theme.white
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontCaption
                                font.bold: true
                            }
                        }

                        background: Rectangle {
                            radius: Theme.radiusButton
                            color: emptyAddButton.down
                                ? Theme.accentStrongPressed
                                : (emptyAddButton.hovered
                                    ? Theme.accentStrongHover : Theme.accentStrong)

                            Behavior on color {
                                ColorAnimation { duration: Theme.hoverMs }
                            }
                        }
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

                    Button {
                        id: emptyFilterButton
                        implicitHeight: 32
                        padding: 0
                        leftPadding: 18
                        rightPadding: 18
                        text: root.emptyActionText
                        onClicked: root.runEmptyAction()

                        contentItem: Text {
                            text: emptyFilterButton.text
                            color: Theme.white
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontCaption
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        background: Rectangle {
                            radius: Theme.radiusButton
                            color: emptyFilterButton.down
                                ? Theme.accentStrongPressed
                                : (emptyFilterButton.hovered
                                    ? Theme.accentStrongHover : Theme.accentStrong)

                            Behavior on color {
                                ColorAnimation { duration: Theme.hoverMs }
                            }
                        }
                    }

                    Button {
                        implicitHeight: 32
                        padding: 0
                        leftPadding: 16
                        rightPadding: 16
                        text: qsTr("添加游戏")
                        onClicked: root.addGameRequested()
                    }
                }
            }
        }
    }
}
