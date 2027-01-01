import QtQuick
import ChangYou

// Small stationary scene ornaments. Only repaint on palette or size changes.
Canvas {
    id: mark
    property bool rain: Theme.rainMix >= 0.5
    property color ink: Theme.accentStrong
    implicitWidth: 24
    implicitHeight: 24
    onRainChanged: requestPaint()
    onInkChanged: requestPaint()

    onPaint: {
        const c = getContext("2d")
        c.reset()
        c.scale(width / 48, height / 48)
        c.fillStyle = ink
        c.strokeStyle = ink
        c.lineCap = "round"
        if (rain) {
            // A falling drop and the concentric rings it leaves.
            c.lineWidth = 2.6
            c.beginPath()
            c.moveTo(24, 3)
            c.bezierCurveTo(23, 8, 16, 15, 16, 20)
            c.bezierCurveTo(16, 31, 32, 31, 32, 20)
            c.bezierCurveTo(32, 15, 25, 8, 24, 3)
            c.fill()
            c.beginPath()
            c.moveTo(12, 28)
            c.bezierCurveTo(-16, 44, 64, 44, 36, 28)
            c.stroke()
            c.beginPath()
            c.moveTo(17, 32)
            c.quadraticCurveTo(24, 35, 31, 32)
            c.stroke()
        } else {
            c.translate(24, 24)
            for (let i = 0; i < 5; ++i) {
                c.beginPath()
                c.moveTo(0, -3)
                c.bezierCurveTo(-6, -7, -10, -16, -3, -22)
                c.lineTo(0, -18)
                c.lineTo(3, -22)
                c.bezierCurveTo(10, -16, 6, -7, 0, -3)
                c.fill()
                c.rotate(Math.PI * 0.4)
            }
        }
    }
}
