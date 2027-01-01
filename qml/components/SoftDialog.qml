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
    property bool customDismiss: false
    signal dismissRequested()
    closePolicy: customDismiss ? Popup.NoAutoClose : Popup.CloseOnEscape

    Overlay.modal: Rectangle {
        color: Qt.alpha(Theme.text, 0.30)
    }

    background: Rectangle {
        radius: Theme.radiusDialog
        color: Theme.dialogBg
        border.width: 1
        border.color: Theme.divider
    }

    header: Item {
        implicitHeight: 54

        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.verticalCenter: parent.verticalCenter
            width: 4
            height: 18
            radius: 2
            color: Theme.accentStrong
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 30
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
            hoverEnabled: true
            onClicked: control.customDismiss ? control.dismissRequested() : control.close()

            contentItem: AppIcon {
                anchors.centerIn: parent
                name: "x"
                iconSize: 16
                color: Theme.textSecondary
            }

            background: Rectangle {
                radius: width / 2
                color: closeButton.hovered ? Theme.accentSoft : "transparent"
                border.width: closeButton.visualFocus ? 2 : 0
                border.color: Theme.accentStrong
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
