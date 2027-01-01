import QtQuick
import QtQuick.Controls
import ChangYou

// A fixed gutter keeps fields clear of the scrollbar. Only follow focus
// inside this form, never a popup or an unrelated field behind it.
ScrollView {
    id: form
    clip: true
    leftPadding: mirrored ? 12 : 0
    rightPadding: mirrored ? 0 : 12
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ScrollBar.vertical: SoftScrollBar {
        parent: form
        x: form.mirrored ? 0 : form.width - width
        y: form.topPadding
        height: form.availableHeight
        policy: ScrollBar.AsNeeded
    }

    function reveal(field: Item) {
        if (!field || !visible || !field.visible) return
        let child = field
        while (child && child !== contentItem) child = child.parent
        if (!child) return
        const pane = contentItem as Flickable
        if (!pane) return
        const y = field.mapToItem(pane.contentItem, 0, 0).y
        const bottom = y + field.height
        const limit = Math.max(0, pane.contentHeight - pane.height)
        if (y < pane.contentY)
            pane.contentY = Math.max(0, y - 6)
        else if (bottom > pane.contentY + pane.height)
            pane.contentY = Math.min(limit, bottom - pane.height + 6)
    }

    onVisibleChanged: if (visible && contentItem) contentItem.contentY = 0

    Connections {
        target: form.Window.window
        enabled: form.visible
        function onActiveFocusItemChanged() {
            Qt.callLater(form.reveal, form.Window.window.activeFocusItem)
        }
    }
}
