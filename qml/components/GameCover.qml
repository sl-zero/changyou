import QtQuick
import ChangYou

// 3:4 game art with three tiers: a normal cover fills the card, a small exe
// icon becomes a blurred backdrop with the icon centered, and a missing or
// unreadable cover falls back to the game name on the theme gradient.
Item {
    id: root

    property string source: ""
    property string gameName: ""
    property bool smallCover: false
    property bool showName: true
    property int radius: Theme.radiusCard

    readonly property bool imageFailed: background.status === Image.Error
    readonly property bool hasCover: source.length > 0 && !imageFailed
    readonly property bool textOnly: !hasCover

    // Always present so async decoding never flashes a blank rectangle.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.accentSoft }
            GradientStop { position: 1.0; color: Theme.surface }
        }
    }

    RoundedImage {
        id: background
        anchors.fill: parent
        source: root.source
        asynchronous: true
        cache: true
        smooth: true
        fillMode: Image.PreserveAspectCrop
        radius: root.radius
        // A low sourceSize makes the upscaled layer intentionally soft when
        // the stored cover is a small exe icon.
        sourceWidth: root.smallCover ? 64
            : Math.max(1, Math.round(width * 2))
        sourceHeight: root.smallCover ? 96
            : Math.max(1, Math.round(height * 2))
        visible: root.hasCover
    }

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: root.hasCover && root.smallCover
        color: "#30101828"
    }

    Image {
        anchors.centerIn: parent
        width: Math.max(48, Math.round(root.width * 0.5))
        height: width
        visible: root.hasCover && root.smallCover
        source: root.source
        asynchronous: true
        retainWhileLoading: true
        cache: true
        smooth: true
        fillMode: Image.PreserveAspectFit
    }

    Text {
        anchors.fill: parent
        anchors.margins: 14
        visible: root.textOnly && root.showName
        text: root.gameName
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        font.bold: true
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        maximumLineCount: 3
        elide: Text.ElideRight
    }
}
