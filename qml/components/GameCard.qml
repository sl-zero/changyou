import QtQuick
import QtQuick.Controls
import ChangYou

// Library cover card. Hovering for 180ms previews the game in the hero panel;
// a single click pins it, and a double click launches only when this card is
// the one currently shown in the hero (identity guard against the first card
// of a fast A-then-B double click winning).
Item {
    id: card
    objectName: "gameCard-" + gameId

    // Bound delegates receive these roles directly from GameListModel.
    required property string gameId
    required property string name
    required property string coverUrl
    required property bool coverSmall
    required property bool running
    required property bool missing
    property bool selected: false

    // Scene coordinates (not card-local) so Main can place the context menu.
    signal contextMenuRequested(string gameId, real sceneX, real sceneY)
    // Hover/pin reveals the small properties button in the top-right corner.
    signal propertiesRequested(string gameId)

    implicitWidth: 168
    implicitHeight: Math.round(implicitWidth * 4 / 3)

    // Move only the artwork. Moving the hit area under a stationary mouse
    // can repeatedly enter and leave at the lower edge.
    property real lift: pointerInside && !Theme.reducedMotion ? 2 : 0
    Behavior on lift {
        NumberAnimation { duration: Theme.hoverMs; easing.type: Easing.OutCubic }
    }

    // Soft accent outline behind the card: solid while selected, faint while
    // hovered so the 180ms intent delay still has immediate feedback.
    Rectangle {
        anchors.fill: shell
        anchors.margins: -2
        radius: Theme.radiusCard + 2
        color: "transparent"
        border.width: 2
        border.color: card.selected ? Theme.accentStrong : Theme.accent
        opacity: card.selected ? 0.9 : (hover.hovered ? 0.35 : 0.0)

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.animMs
                easing.type: Easing.OutCubic
            }
        }
    }

    Rectangle {
        id: shell
        anchors.fill: parent
        anchors.topMargin: -card.lift
        anchors.bottomMargin: card.lift
        radius: Theme.radiusCard
        color: Theme.cardBg
        border.width: card.selected ? 0 : 1
        border.color: Theme.divider
        clip: true

        // Game-derived art: a real cover fills the card, a small exe icon gets
        // a blurred backdrop with the icon centered, and a missing cover falls
        // back to the game name instead of unrelated AI scenery.
        GameCover {
            id: gameCover
            anchors.fill: parent
            source: card.coverUrl
            smallCover: card.coverSmall
            gameName: card.name
            showName: true
            radius: Theme.radiusCard
        }

        // Readability scrim behind the name. The text-only cover already shows
        // the name centered, so the bottom label is hidden in that case.
        Rectangle {
            anchors {
                left: parent.left
                right: parent.right
                bottom: parent.bottom
            }
            height: Math.round(parent.height * 0.4)
            bottomLeftRadius: Theme.radiusCard
            bottomRightRadius: Theme.radiusCard
            visible: !gameCover.textOnly
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#00101828" }
                GradientStop { position: 1.0; color: "#D9101828" }
            }
        }

        HintText {
            anchors {
                left: parent.left
                right: launchButton.left
                bottom: parent.bottom
                leftMargin: 10
                rightMargin: 6
                bottomMargin: 10
            }
            visible: !gameCover.textOnly
            text: card.name
            color: "#FFFFFF"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            font.bold: true
            elide: Text.ElideRight
        }

        Rectangle {
            visible: card.missing
            anchors {
                left: parent.left
                top: parent.top
                leftMargin: 8
                topMargin: 8
            }
            width: missingLabel.implicitWidth + 16
            height: 22
            radius: 11
            // Darker than the pastel danger token so the white label keeps a
            // readable ~5.9:1 contrast.
            color: Theme.dangerBadge

            Text {
                id: missingLabel
                anchors.centerIn: parent
                text: qsTr("路径失效")
                color: "#FFFFFF"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                font.bold: true
            }
        }

        Rectangle {
            visible: card.running
            anchors {
                right: parent.right
                top: parent.top
                rightMargin: 8
                topMargin: propertyButton.visible ? 42 : 8
            }
            width: runningRow.implicitWidth + 16
            height: 22
            radius: 11
            color: Theme.surfaceStrong

            Row {
                id: runningRow
                anchors.centerIn: parent
                spacing: 5

                Rectangle {
                    width: 7
                    height: 7
                    radius: 3.5
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.success
                }

                Text {
                    text: qsTr("运行中")
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    font.bold: true
                }
            }
        }

        // Appears when this card becomes the hero preview/pin (the same 180ms
        // hover intent), giving a one-click path to properties.
        Button {
            id: propertyButton
            objectName: "gamePropertiesButton"
            anchors {
                top: parent.top
                right: parent.right
                topMargin: 8
                rightMargin: 8
            }
            width: 28
            height: 28
            padding: 0
            z: 3
            visible: App.heroGameId === card.gameId
            Accessible.name: qsTr("游戏属性")
            onClicked: card.propertiesRequested(card.gameId)

            contentItem: AppIcon {
                anchors.centerIn: parent
                name: "settings"
                color: Theme.text
                iconSize: 15
            }

            background: Rectangle {
                radius: width / 2
                color: propertyButton.hovered
                    ? Theme.surfaceStrong : Qt.rgba(1, 1, 1, 0.78)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.55)
            }
        }

        // Small primary action in the corner. Disabled while the game is
        // running; the running pill above carries the status. Implemented as
        // a real Button so keyboard focus and accessibility keep working.
        Button {
            id: launchButton
            objectName: "cardLaunch-" + card.gameId
            anchors {
                right: parent.right
                bottom: parent.bottom
                rightMargin: 8
                bottomMargin: 6
            }
            text: qsTr("启动")
            // A missing executable has no launch target; the card badge and
            // the context menu's 重新定位 entry carry the recovery path.
            enabled: !card.running && !card.missing
            implicitWidth: Math.max(52, implicitContentWidth + 20)
            implicitHeight: 28
            padding: 0
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            font.bold: true
            onClicked: App.launchGame(card.gameId)

            contentItem: Text {
                text: launchButton.text
                color: "#FFFFFF"
                font: launchButton.font
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }

            background: Rectangle {
                radius: height / 2
                color: !launchButton.enabled
                    ? Theme.launchDisabled
                    : (launchButton.down
                        ? Theme.accentStrongPressed
                        : (launchButton.hovered
                            ? Theme.accentStrongHover : Theme.accentStrong))
                opacity: launchButton.enabled ? 1.0 : 0.75

                Behavior on color {
                    enabled: Theme.animateControls
                    ColorAnimation { duration: Theme.animMs }
                }
            }
        }
    }

    // Keep hit testing on the stable card bounds, including its child buttons.
    // The grid owns the timers so two cards cannot race to update the hero.
    readonly property bool pointerInside: hover.hovered

    HoverHandler { id: hover }

    TapHandler {
        acceptedButtons: Qt.RightButton

        onSingleTapped: (eventPoint) => {
            if (card.gameId.length === 0) return
            const scene = card.mapToItem(null, eventPoint.position.x,
                                         eventPoint.position.y)
            card.contextMenuRequested(card.gameId, scene.x, scene.y)
        }
    }

    TapHandler {
        acceptedButtons: Qt.LeftButton

        onSingleTapped: {
            if (card.gameId.length > 0) App.pinGame(card.gameId)
        }

        onDoubleTapped: {
            if (card.gameId.length === 0) return
            // Only the card that is already current may launch. A fast
            // double click that starts on A but finishes on B therefore pins
            // B instead of launching A.
            if (App.heroGameId === card.gameId) {
                App.launchGame(card.gameId)
            } else {
                App.pinGame(card.gameId)
            }
        }
    }
}
