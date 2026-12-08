import QtQuick
import QtQuick.Controls
import ChangYou

// Menu with the app's surface skin and a width floor. Qt's Basic Menu relies
// on its default background's implicitWidth (200); replacing the background
// without a floor collapses the menu to its padding (the white-strip bug).
Menu {
    id: control

    property int minimumWidth: 240

    padding: 6
    implicitWidth: Math.max(minimumWidth,
        contentWidth + leftPadding + rightPadding)

    background: Rectangle {
        implicitWidth: control.minimumWidth
        radius: Theme.radiusCard
        color: Theme.surfaceStrong
        border.width: 1
        border.color: Theme.divider
    }
}
