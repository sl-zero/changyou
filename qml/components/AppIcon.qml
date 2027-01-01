pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import ChangYou

// Lucide outline icon rendered from qrc and tinted at runtime. The source
// image stays invisible; MultiEffect draws a colorised copy so hover/selected
// states can change colour without shipping duplicate SVGs.
Item {
    id: root

    property string name: ""
    property color color: Theme.textSecondary
    property int iconSize: 20

    implicitWidth: iconSize
    implicitHeight: iconSize

    Image {
        anchors.fill: parent
        asynchronous: false
        cache: true
        fillMode: Image.PreserveAspectFit
        smooth: true
        source: root.name.length > 0 ? Theme.icon(root.name) : ""
        sourceSize.width: root.iconSize * 2
        sourceSize.height: root.iconSize * 2
        visible: root.name.length > 0

        layer.enabled: root.name.length > 0
        layer.effect: MultiEffect {
            colorization: 1.0
            colorizationColor: root.color
        }
    }
}
