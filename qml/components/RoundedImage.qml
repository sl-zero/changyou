import QtQuick
import QtQuick.Effects

// Image with a rounded-rectangle mask. Qt's Item::clip is rectangular, so a
// plain Image inside a rounded Rectangle leaves square corners (and a visible
// seam against the border). ShaderEffectSource + MultiEffect keeps the image
// asynchronous/cacheable while the mask owns the corner shape.
Item {
    id: root

    property alias source: image.source
    property alias fillMode: image.fillMode
    property alias asynchronous: image.asynchronous
    property alias cache: image.cache
    property alias smooth: image.smooth
    property alias status: image.status
    property real sourceWidth: 0
    property real sourceHeight: 0
    property int radius: 16

    Image {
        id: image
        anchors.fill: parent
        sourceSize.width: root.sourceWidth
        sourceSize.height: root.sourceHeight
        retainWhileLoading: true
        visible: false
    }

    MultiEffect {
        anchors.fill: parent
        source: image
        maskEnabled: true
        maskSource: mask
    }

    // MultiEffect requires the maskSource to be an Item with layer.enabled;
    // a bare Rectangle here is rendered as an empty mask and hides the image.
    Item {
        id: mask
        anchors.fill: parent
        layer.enabled: true
        visible: false

        Rectangle {
            anchors.fill: parent
            radius: root.radius
            color: "white"
            antialiasing: false
        }
    }
}
