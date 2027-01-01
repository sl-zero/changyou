import QtQuick
import QtQuick.Controls
import ChangYou

// Themed checkbox: rounded accent square + soft label.
CheckBox {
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
        radius: 5
        color: control.checked ? Theme.accentStrong : Theme.surfaceStrong
        border.width: 1
        border.color: control.checked ? Theme.accentStrong : Theme.divider

        Text {
            anchors.centerIn: parent
            visible: control.checked
            text: "✓"
            color: "#FFFFFF"
            font.pixelSize: 12
            font.bold: true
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
