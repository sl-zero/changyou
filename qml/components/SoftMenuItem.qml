import QtQuick
import QtQuick.Controls
import ChangYou

// Menu item skinned to match the rest of the app.
MenuItem {
    id: control

    hoverEnabled: true
    implicitHeight: 34
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontCaption

    contentItem: HintText {
        leftPadding: 14
        rightPadding: control.subMenu ? 26 : 14
        text: control.text
        color: control.enabled ? Theme.text : Theme.textMuted
        font: control.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    arrow: Text {
        x: control.width - width - 12
        y: control.topPadding + (control.availableHeight - height) / 2
        visible: control.subMenu !== null
        text: "›"
        color: Theme.textSecondary
        font.pixelSize: 16
    }

    background: Rectangle {
        radius: Theme.radiusSmall
        color: control.highlighted ? Theme.accentSoft : "transparent"
    }
}
