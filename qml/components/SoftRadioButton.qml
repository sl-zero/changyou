import QtQuick
import QtQuick.Controls
import ChangYou

// Themed radio button used by the add-game save-location choice.
RadioButton {
    id: control

    spacing: 8
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontCaption

    hoverEnabled: true
    background: Rectangle {
        radius: 6
        color: control.hovered && control.enabled ? Theme.selectedBg : "transparent"
        border.width: control.visualFocus ? 2 : 0
        border.color: Theme.accentStrong
    }

    indicator: Rectangle {
        implicitWidth: 18
        implicitHeight: 18
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: 9
        color: Theme.surfaceStrong
        border.width: 1
        border.color: control.checked ? Theme.accentStrong : Theme.divider

        Rectangle {
            anchors.centerIn: parent
            width: 8
            height: 8
            radius: 4
            color: Theme.accentStrong
            visible: control.checked
        }
    }

    contentItem: Text {
        text: control.text
        font: control.font
        color: Theme.text
        leftPadding: control.indicator.width + control.spacing
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
    }
}
