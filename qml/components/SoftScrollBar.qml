import QtQuick
import QtQuick.Controls
import ChangYou

// Thin themed scroll bar. Callers keep their policy (AsNeeded/AlwaysOff).
ScrollBar {
    id: control

    width: 6
    // Basic style defaults to padding: 2, which would shrink a 6px bar's
    // contentItem to 2px.
    padding: 0

    background: Rectangle {
        color: "transparent"
    }

    contentItem: Rectangle {
        radius: width / 2
        color: control.pressed ? Theme.textMuted : Theme.divider
        opacity: control.size >= 1 ? 0 : (control.active ? 1.0 : 0.7)
    }
}
