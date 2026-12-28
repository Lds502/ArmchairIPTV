import QtQuick

// The Armchair mark: a glowing A with a play button in it, in the accent of the chosen
// theme, with no tile behind it. armchair.svg is the same picture for icons and the README.
Item {
    id: logo
    property color body: "#f472b6"
    property color ink: "#170e14"          // not used any more; kept so existing uses still work
    property real dx: 0                    // the picture can be moved, in hundredths of its size
    property real dy: 0
    width: 100
    height: 100
    property real pad: width * 0.3         // the picture may be moved or glow beyond its box: the canvas reaches past it

    function mixc(a, b, t) { return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1) }

    Canvas {
        x: -logo.pad; y: -logo.pad
        width: logo.width + 2 * logo.pad
        height: logo.height + 2 * logo.pad
        onPaint: {
            var c = getContext("2d")
            c.reset()
            var k = Math.min(logo.width, logo.height) / 100
            var p = logo.pad
            // the theme's accent, and its highlight (as in the app icon): a little lighter, same hue
            var col = logo.body
            var hi = Qt.hsla(col.hslHue, col.hslSaturation, Math.min(1, col.hslLightness + 0.17), 1)
            var m = 0.88
            function X(x) { return p + (6 + logo.dx + x * m) * k }
            function Y(y) { return p + (3 + logo.dy + y * m) * k }
            c.lineCap = "round"; c.lineJoin = "round"
            c.beginPath(); c.moveTo(X(22), Y(85)); c.lineTo(X(50), Y(19)); c.lineTo(X(78), Y(85))
            var lg = c.createLinearGradient(X(35), Y(19), X(65), Y(85))
            lg.addColorStop(0, hi); lg.addColorStop(1, col)
            c.shadowColor = Qt.rgba(hi.r, hi.g, hi.b, 0.55); c.shadowBlur = 8 * m * k     // the soft glow
            c.strokeStyle = lg; c.lineWidth = 13 * m * k; c.stroke()
            c.beginPath(); c.moveTo(X(43.5), Y(59)); c.lineTo(X(43.5), Y(77)); c.lineTo(X(59), Y(68)); c.closePath()
            c.fillStyle = hi; c.fill(); c.strokeStyle = hi; c.lineWidth = 3.5 * m * k; c.stroke()
            c.shadowBlur = 0
        }
        Connections { target: logo; function onBodyChanged() { requestPaint() } }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Connections { target: logo; function onDxChanged() { requestPaint() } function onDyChanged() { requestPaint() } }
    }
}
