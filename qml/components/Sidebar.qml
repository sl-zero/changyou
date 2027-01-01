import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ChangYou

// Fixed navigation rail. The three library views map to App.viewMode so the
// selected state always mirrors the active filter; Settings opens the
// settings dialog through Main.qml.
Rectangle {
    id: root

    readonly property var navModel: [
        { "label": qsTr("全部游戏"), "mode": "all", "icon": "library" },
        { "label": qsTr("最近游玩"), "mode": "recent", "icon": "clock" },
        { "label": qsTr("我的收藏"), "mode": "favorites", "icon": "heart" }
    ]

    signal addGameRequested()
    signal settingsRequested()

    implicitWidth: Theme.sidebarWidth
    color: Theme.sidebarBg

    Rectangle {
        anchors {
            top: parent.top
            right: parent.right
            bottom: parent.bottom
        }
        width: 1
        color: Theme.divider
    }

    ColumnLayout {
        anchors {
            fill: parent
            leftMargin: 16
            rightMargin: 16
            topMargin: 20
            bottomMargin: 20
        }
        spacing: 4

        Text {
            Layout.leftMargin: 14
            Layout.bottomMargin: 10
            text: qsTr("游戏库")
            color: Theme.textMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            font.letterSpacing: 2
        }

        Repeater {
            model: root.navModel

            delegate: Button {
                id: navButton
                objectName: "nav-" + modelData.mode

                required property int index
                required property var modelData

                readonly property bool selected: App.viewMode === modelData.mode

                Layout.fillWidth: true
                Layout.preferredHeight: Theme.navItemHeight
                text: modelData.label
                hoverEnabled: true
                padding: 0
                flat: true
                onClicked: App.setViewMode(modelData.mode)

                contentItem: Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10

                    AppIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        color: navButton.selected ? Theme.accentStrong : Theme.textSecondary
                        iconSize: 18
                        name: navButton.modelData.icon
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: navButton.text
                        color: navButton.selected
                            ? Theme.accentStrong
                            : Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        font.bold: navButton.selected
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                }

                background: Rectangle {
                    radius: Theme.radiusNav
                    border.width: navButton.visualFocus ? 2 : 0
                    border.color: Theme.accentStrong
                    color: "transparent"

                    // Fade a fixed tint. Interpolating from transparent black
                    // to a light background produces a gray flash mid-hover.
                    Rectangle {
                        anchors.fill: parent
                        radius: parent.radius
                        color: Theme.accentSoft
                        opacity: navButton.selected ? 1 : (navButton.hovered ? 0.34 : 0)
                        Behavior on opacity {
                            NumberAnimation { duration: Theme.hoverMs; easing.type: Easing.OutCubic }
                        }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: 3
                        height: 18
                        radius: 1.5
                        color: Theme.accentStrong
                        visible: navButton.selected
                    }

                    Text {
                        anchors.right: parent.right
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        visible: navButton.index !== 1
                        text: navButton.index === 0 ? App.totalGameCount : App.favoriteCount
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontCaption
                        color: navButton.selected ? Theme.accentStrong : Theme.textMuted
                    }
                }
            }
        }

        Button {
            id: addButton
            objectName: "nav-add"

            Layout.fillWidth: true
            Layout.preferredHeight: 44
            Layout.topMargin: 16
            text: qsTr("添加游戏")
            padding: 0
            onClicked: root.addGameRequested()
            Accessible.name: qsTr("添加游戏")

            contentItem: Item {
                Row {
                    anchors.centerIn: parent
                    spacing: 8

                    AppIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.white
                        iconSize: 16
                        name: "plus"
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: addButton.text
                        color: Theme.white
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        font.bold: true
                    }
                }
            }

            background: Rectangle {
                radius: Theme.radiusButton
                border.width: addButton.visualFocus ? 2 : 0
                border.color: Theme.text
                color: addButton.down
                    ? Theme.accentStrongPressed
                    : (addButton.hovered
                        ? Theme.accentStrongHover : Theme.accentStrong)

                Behavior on color {
                    enabled: Theme.animateControls
                    ColorAnimation {
                        duration: Theme.hoverMs
                        easing.type: Easing.OutCubic
                    }
                }
            }
        }

        Item {
            Layout.fillHeight: true
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.bottomMargin: 10
            color: Theme.divider
        }

        Row {
            Layout.leftMargin: 14
            Layout.bottomMargin: 6
            spacing: 10
            AppIcon {
                anchors.verticalCenter: parent.verticalCenter
                name: "save"
                iconSize: 17
                color: App.autoBackup || Backup.busy ? Theme.accentStrong : Theme.textMuted
            }
            Text {
                text: Backup.busy ? qsTr("正在处理存档…")
                    : App.autoBackup ? qsTr("自动备份已开启") : qsTr("自动备份未开启")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontCaption
                color: Theme.textSecondary
            }
        }

        Button {
            id: settingsButton
            objectName: "nav-settings"

            Layout.fillWidth: true
            Layout.preferredHeight: Theme.navItemHeight
            text: qsTr("设置")
            hoverEnabled: true
            padding: 0
            flat: true
            onClicked: root.settingsRequested()

            contentItem: Row {
                anchors.left: parent.left
                anchors.leftMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                AppIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    color: settingsButton.hovered ? Theme.text : Theme.textSecondary
                    iconSize: 18
                    name: "settings"
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: settingsButton.text
                    color: settingsButton.hovered ? Theme.text : Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    verticalAlignment: Text.AlignVCenter
                }
            }

            background: Rectangle {
                radius: Theme.radiusNav
                color: Theme.accentSoft
                opacity: settingsButton.hovered ? 0.34 : 0

                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.hoverMs
                        easing.type: Easing.OutCubic
                    }
                }
            }
        }
    }
}
