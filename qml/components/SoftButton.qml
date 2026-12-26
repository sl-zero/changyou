import QtQuick
import QtQuick.Controls
import ChangYou

// Rounded pill button used across dialogs. Keeps the standard Button API
// (text/checked/highlighted/enabled/onClicked/Layout) so callers only need to
// change the type name.
Button {
    id: control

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
            : (control.highlighted ? "#FFFFFF" : Theme.text)
        font: control.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: Theme.radiusButton
        color: !control.enabled
            ? Theme.launchDisabled
            : (control.highlighted
                ? (control.down ? Theme.accentStrongPressed
                    : control.hovered ? Theme.accentStrongHover
                    : Theme.accentStrong)
                : (control.hovered ? Theme.neutralHover : Theme.surfaceStrong))
        border.width: control.visualFocus ? 2 : (control.highlighted ? 0 : 1)
        border.color: control.visualFocus ? Theme.text : Theme.divider

        Behavior on color {
            ColorAnimation { duration: Theme.hoverMs }
        }
    }
}
