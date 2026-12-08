import QtQuick
import QtQuick.Controls
import ChangYou

// 1px themed divider that matches SoftMenu's rounded surface.
MenuSeparator {
    id: control

    padding: 2

    contentItem: Rectangle {
        implicitHeight: 1
        color: Theme.divider
    }
}
