import QtQuick
import QtQuick.Controls
import ChangYou

// Rounded input used by the add/properties/settings dialogs and the library
// search box. Inherits TextField so text/placeholder/readOnly/Layout keep
// working unchanged.
TextField {
    id: control

    implicitHeight: 34
    leftPadding: 12
    rightPadding: 12
    color: Theme.text
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.accent
    selectedTextColor: "#FFFFFF"
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontCaption
    selectByMouse: true

    background: Rectangle {
        radius: Theme.radiusButton
        color: Theme.surfaceStrong
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? Theme.accentStrong : Theme.divider
    }
}
