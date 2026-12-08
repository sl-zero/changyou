import QtQuick
import QtQuick.Controls
import ChangYou

// Shared dialog shell: rounded surface, themed title row and a close button.
// Dialogs keep their own contentItem/footer and only choose width/height/title.
Dialog {
    id: control

    modal: true
    padding: 20
    anchors.centerIn: Overlay.overlay
    closePolicy: Popup.CloseOnEscape

    background: Rectangle {
        radius: 18
        color: Theme.dialogBg
        border.width: 1
        border.color: "#22000000"
    }

    header: Item {
        implicitHeight: 52

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 20
            anchors.right: parent.right
            anchors.rightMargin: 60
            anchors.verticalCenter: parent.verticalCenter
            text: control.title
            color: Theme.text
            font.family: Theme.displayFamily
            font.pixelSize: Theme.fontTitle
            font.bold: true
            elide: Text.ElideRight
        }

        Button {
            id: closeButton
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            width: 30
            height: 30
            padding: 0
            Accessible.name: qsTr("关闭")
            onClicked: control.close()

            contentItem: AppIcon {
                anchors.centerIn: parent
                name: "x"
                iconSize: 16
                color: Theme.textSecondary
            }

            background: Rectangle {
                radius: width / 2
                color: closeButton.hovered ? Theme.accentSoft : "transparent"
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.divider
        }
    }
}
