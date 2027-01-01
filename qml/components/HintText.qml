pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import ChangYou

// Keep literal file paths and titles readable, including strings that look
// like HTML. Allocate the popup only when an elided value is inspected.
Text {
    id: label
    textFormat: Text.PlainText
    elide: Text.ElideRight
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontCaption
    color: Theme.text
    HoverHandler { id: pointer; blocking: false }
    Loader {
        active: label.truncated && pointer.hovered
        sourceComponent: Component {
            ToolTip {
                parent: label
                visible: true
                delay: 500
                padding: 10
                width: Math.min(540, Math.max(80, body.implicitWidth + 20))
                contentItem: Text {
                    id: body
                    text: label.text
                    textFormat: Text.PlainText
                    color: Theme.white
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 10
                    elide: Text.ElideRight
                }
                background: Rectangle { radius: 8; color: Theme.toastBg }
            }
        }
    }
}
