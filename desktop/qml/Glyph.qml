import QtQuick

// Media icons drawn rather than taken from a font, so they match. Set width (the height follows), kind and col.
Canvas {
    id: g
    property string kind: ""
    property color col: "#ffffff"
    width: 24
    height: width
    onKindChanged: requestPaint()
    onColChanged: requestPaint()
    onWidthChanged: requestPaint()
    onPaint: {
        var c = getContext("2d")
        c.reset()
        var w = width, h = height
        c.fillStyle = col
        c.strokeStyle = col
        c.lineWidth = w * 0.13
        c.lineCap = "round"
        function poly(p) {
            c.beginPath()
            c.moveTo(p[0] * w, p[1] * h)
            for (var i = 2; i < p.length; i += 2) c.lineTo(p[i] * w, p[i + 1] * h)
            c.closePath()
            c.fill()
        }
        function rr(x, y, w2, h2, r) {
            c.beginPath()
            c.moveTo(x + r, y)
            c.lineTo(x + w2 - r, y); c.quadraticCurveTo(x + w2, y, x + w2, y + r)
            c.lineTo(x + w2, y + h2 - r); c.quadraticCurveTo(x + w2, y + h2, x + w2 - r, y + h2)
            c.lineTo(x + r, y + h2); c.quadraticCurveTo(x, y + h2, x, y + h2 - r)
            c.lineTo(x, y + r); c.quadraticCurveTo(x, y, x + r, y)
            c.closePath()
        }
        c.lineJoin = "round"
        if (kind === "search") {
            c.lineWidth = w * 0.1
            c.beginPath(); c.arc(0.43 * w, 0.43 * h, 0.28 * w, 0, Math.PI * 2); c.stroke()
            c.beginPath(); c.moveTo(0.64 * w, 0.64 * h); c.lineTo(0.9 * w, 0.9 * h); c.stroke()
        } else if (kind === "tv") {
            c.lineWidth = w * 0.09
            rr(0.08 * w, 0.14 * h, 0.84 * w, 0.58 * h, 0.09 * w); c.stroke()
            c.beginPath(); c.moveTo(0.3 * w, 0.88 * h); c.lineTo(0.7 * w, 0.88 * h)
            c.moveTo(0.5 * w, 0.72 * h); c.lineTo(0.5 * w, 0.88 * h); c.stroke()
        } else if (kind === "guide") {
            c.lineWidth = w * 0.09
            rr(0.08 * w, 0.12 * h, 0.84 * w, 0.76 * h, 0.09 * w); c.stroke()
            c.beginPath()
            c.moveTo(0.08 * w, 0.38 * h); c.lineTo(0.92 * w, 0.38 * h)
            c.moveTo(0.34 * w, 0.38 * h); c.lineTo(0.34 * w, 0.88 * h)
            c.moveTo(0.34 * w, 0.62 * h); c.lineTo(0.92 * w, 0.62 * h)
            c.stroke()
        } else if (kind === "movie") {
            c.lineWidth = w * 0.09
            rr(0.08 * w, 0.18 * h, 0.84 * w, 0.64 * h, 0.1 * w); c.stroke()
            poly([0.42, 0.36, 0.68, 0.5, 0.42, 0.64])
        } else if (kind === "shows") {
            c.lineWidth = w * 0.09
            rr(0.24 * w, 0.1 * h, 0.66 * w, 0.5 * h, 0.08 * w); c.stroke()
            c.globalCompositeOperation = "destination-out"
            rr(0.1 * w, 0.3 * h, 0.66 * w, 0.58 * h, 0.08 * w); c.fill()
            c.globalCompositeOperation = "source-over"
            rr(0.1 * w, 0.3 * h, 0.66 * w, 0.58 * h, 0.08 * w); c.stroke()
            poly([0.37, 0.48, 0.55, 0.59, 0.37, 0.7])
        } else if (kind === "staro") {
            c.lineWidth = w * 0.09
            c.beginPath()
            for (var j = 0; j < 10; j++) {
                var rr2 = (j % 2 === 0 ? 0.46 : 0.2) * w
                var aa = -Math.PI / 2 + j * Math.PI / 5
                var qx = w / 2 + rr2 * Math.cos(aa), qy = h * 0.54 + rr2 * Math.sin(aa)
                if (j === 0) c.moveTo(qx, qy); else c.lineTo(qx, qy)
            }
            c.closePath(); c.stroke()
        } else if (kind === "rec") {
            c.lineWidth = w * 0.09
            c.beginPath(); c.arc(w / 2, h / 2, 0.4 * w, 0, Math.PI * 2); c.stroke()
            c.beginPath(); c.arc(w / 2, h / 2, 0.19 * w, 0, Math.PI * 2); c.fill()
        } else if (kind === "resume") {
            c.lineWidth = w * 0.09
            c.beginPath(); c.arc(w / 2, h / 2, 0.4 * w, 0.35, Math.PI * 2 - 0.35); c.stroke()
            poly([0.4, 0.32, 0.4, 0.68, 0.7, 0.5])
        } else if (kind === "gear") {
            c.lineWidth = w * 0.085
            c.beginPath()
            var first = true
            for (var t = 0; t < 8; t++) {
                var a0 = t * Math.PI / 4
                var pts = [[a0 - 0.2, 0.34], [a0 - 0.13, 0.47], [a0 + 0.13, 0.47], [a0 + 0.2, 0.34]]
                for (var q = 0; q < 4; q++) {
                    var gx = w / 2 + pts[q][1] * w * Math.cos(pts[q][0])
                    var gy = h / 2 + pts[q][1] * h * Math.sin(pts[q][0])
                    if (first) { c.moveTo(gx, gy); first = false } else c.lineTo(gx, gy)
                }
            }
            c.closePath(); c.stroke()
            c.beginPath(); c.arc(w / 2, h / 2, 0.15 * w, 0, Math.PI * 2); c.stroke()
        } else if (kind === "play") poly([0.25, 0.14, 0.88, 0.5, 0.25, 0.86])
        else if (kind === "pause") {
            c.fillRect(0.2 * w, 0.16 * h, 0.2 * w, 0.68 * h)
            c.fillRect(0.6 * w, 0.16 * h, 0.2 * w, 0.68 * h)
        } else if (kind === "back") {
            poly([0.52, 0.22, 0.52, 0.78, 0.06, 0.5])
            poly([0.96, 0.22, 0.96, 0.78, 0.5, 0.5])
        } else if (kind === "fwd") {
            poly([0.48, 0.22, 0.48, 0.78, 0.94, 0.5])
            poly([0.04, 0.22, 0.04, 0.78, 0.5, 0.5])
        } else if (kind === "prev") {
            c.fillRect(0.14 * w, 0.2 * h, 0.13 * w, 0.6 * h)
            poly([0.88, 0.2, 0.88, 0.8, 0.34, 0.5])
        } else if (kind === "next") {
            c.fillRect(0.73 * w, 0.2 * h, 0.13 * w, 0.6 * h)
            poly([0.12, 0.2, 0.12, 0.8, 0.66, 0.5])
        } else if (kind === "star") {
            c.beginPath()
            for (var i = 0; i < 10; i++) {
                var r = (i % 2 === 0 ? 0.46 : 0.2) * w
                var a = -Math.PI / 2 + i * Math.PI / 5
                var px = w / 2 + r * Math.cos(a), py = h * 0.54 + r * Math.sin(a)
                if (i === 0) c.moveTo(px, py); else c.lineTo(px, py)
            }
            c.closePath()
            c.fill()
        } else if (kind === "rec") {
            c.beginPath()
            c.arc(w / 2, h / 2, w * 0.32, 0, Math.PI * 2)
            c.fill()
        } else if (kind === "tracks") {
            c.beginPath()
            c.moveTo(0.1 * w, 0.28 * h); c.lineTo(0.9 * w, 0.28 * h)
            c.moveTo(0.1 * w, 0.5 * h); c.lineTo(0.9 * w, 0.5 * h)
            c.moveTo(0.1 * w, 0.72 * h); c.lineTo(0.9 * w, 0.72 * h)
            c.stroke()
            c.fillStyle = "#808080"
            c.fillRect(0.58 * w, 0.18 * h, 0.16 * w, 0.2 * h)
            c.fillRect(0.28 * w, 0.4 * h, 0.16 * w, 0.2 * h)
            c.fillRect(0.58 * w, 0.62 * h, 0.16 * w, 0.2 * h)
        } else if (kind === "stop") {
            c.fillRect(0.26 * w, 0.26 * h, 0.48 * w, 0.48 * h)
        } else if (kind === "close") {
            c.beginPath()
            c.moveTo(0.22 * w, 0.22 * h); c.lineTo(0.78 * w, 0.78 * h)
            c.moveTo(0.78 * w, 0.22 * h); c.lineTo(0.22 * w, 0.78 * h)
            c.stroke()
        }
    }
}
