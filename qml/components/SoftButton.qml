import QtQuick
import QtQuick.Controls
import ChangYou

// Rounded pill button used across dialogs. Keeps the standard Button API
// (text/checked/highlighted/enabled/onClicked/Layout) so callers only need to
// change the type name.
Button {
    id: control

    property bool destructive: false
    hoverEnabled: true

    implicitHeight: 34
    implicitWidth: Math.max(76, implicitContentWidth + 28)
    padding: 0
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontCaption
    font.bold: true

    contentItem: Text {
        text: control.text
        color: !control.enabled
            ? Theme.textMuted
            : (control.highlighted ? Theme.white
                : (control.destructive ? Theme.dangerText : Theme.text))
        font: control.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: Theme.radiusButton
        color: !control.enabled
            ? Theme.launchDisabled
            : (control.destructive && control.highlighted
                ? (control.down ? "#882E25" : (control.hovered ? "#A93226" : Theme.dangerText))
                : control.highlighted
                ? (control.down ? Theme.accentStrongPressed
                    : control.hovered ? Theme.accentStrongHover
                    : Theme.accentStrong)
                : (control.down ? Theme.accentSoft
                    : control.hovered ? Theme.selectedBg : Theme.panelBg))
        border.width: control.visualFocus ? 2 : (control.highlighted ? 0 : 1)
        border.color: control.visualFocus ? Theme.text : Theme.divider

        Behavior on color {
            enabled: Theme.animateControls
            ColorAnimation { duration: Theme.hoverMs }
        }
    }
}
