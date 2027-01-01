pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import ChangYou

// Rounded combo box with a themed popup. Inherits ComboBox so model,
// currentIndex, onActivated and Layout keep working.
ComboBox {
    id: control

    implicitHeight: 34
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontCaption

    contentItem: Text {
        leftPadding: 12
        rightPadding: 32
        text: control.displayText
        color: control.enabled ? Theme.text : Theme.textMuted
        font: control.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Text {
        x: control.width - width - 12
        y: control.topPadding + (control.availableHeight - height) / 2
        text: "⌄"
        color: Theme.textSecondary
        font.pixelSize: 15
        font.bold: true
    }

    background: Rectangle {
        radius: Theme.radiusButton
        color: Theme.surfaceStrong
        border.width: 1
        border.color: control.activeFocus ? Theme.accentStrong : Theme.divider
    }

    delegate: ItemDelegate {
        id: item
        required property int index
        objectName: "comboOption" + index
        width: ListView.view ? ListView.view.width : control.width
        highlighted: control.highlightedIndex === index
        height: 34
        padding: 0

        contentItem: Text {
            leftPadding: 12
            rightPadding: 12
            text: control.textAt(item.index)
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontCaption
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        background: Rectangle {
            radius: Theme.radiusSmall
            color: item.highlighted ? Theme.accentSoft : "transparent"
        }
    }

    popup: Popup {
        y: control.height
        width: control.width
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 280)
        padding: 4

        background: Rectangle {
            radius: Theme.radiusButton
            color: Theme.panelBg
            border.width: 1
            border.color: Theme.divider
        }

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.delegateModel
            currentIndex: control.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
        }
    }
}
