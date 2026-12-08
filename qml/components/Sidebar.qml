import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import ChangYou

// Fixed navigation rail. The three library views map to App.viewMode so the
// selected state always mirrors the active filter; Settings opens the
// read-only settings dialog through Main.qml.
Rectangle {
    id: root

    readonly property var navModel: [
        { "label": qsTr("库"), "mode": "all", "icon": "library" },
        { "label": qsTr("最近"), "mode": "recent", "icon": "clock" },
        { "label": qsTr("收藏"), "mode": "favorites", "icon": "heart" }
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

        Repeater {
            model: root.navModel

            delegate: Button {
                id: navButton

                required property int index
                required property var modelData

                readonly property bool selected: App.viewMode === modelData.mode

                Layout.fillWidth: true
                Layout.preferredHeight: Theme.navItemHeight
                text: modelData.label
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
                        color: navButton.selected ? Theme.text : Theme.textSecondary
                        iconSize: 18
                        name: modelData.icon
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: navButton.text
                        color: navButton.selected
                            ? Theme.text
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
                    color: navButton.selected
                        ? Theme.accentSoft
                        : (navButton.hovered ? Theme.neutralHover : "transparent")

                    Behavior on color {
                        ColorAnimation {
                            duration: Theme.hoverMs
                            easing.type: Easing.OutCubic
                        }
                    }
                }
            }
        }

        Button {
            id: addButton

            Layout.fillWidth: true
            Layout.preferredHeight: 44
            Layout.topMargin: 16
            text: qsTr("添加游戏")
            padding: 0
            onClicked: root.addGameRequested()
            Accessible.name: qsTr("添加游戏")

            contentItem: Row {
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

            background: Rectangle {
                radius: Theme.radiusButton
                color: addButton.down
                    ? Theme.accentStrongPressed
                    : (addButton.hovered
                        ? Theme.accentStrongHover : Theme.accentStrong)

                Behavior on color {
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

        Button {
            id: settingsButton

            Layout.fillWidth: true
            Layout.preferredHeight: Theme.navItemHeight
            text: qsTr("设置")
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
                color: settingsButton.hovered
                    ? Theme.neutralHover
                    : "transparent"

                Behavior on color {
                    ColorAnimation {
                        duration: Theme.hoverMs
                        easing.type: Easing.OutCubic
                    }
                }
            }
        }
    }
}
