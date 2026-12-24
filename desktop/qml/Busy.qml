import QtQuick

// A small ring of dots turning: "something is happening".
Item {
    id: b
    property real size: 24
    property color color: "white"
    width: size
    height: size
    RotationAnimator on rotation {
        from: 0; to: 360; duration: 1000
        loops: Animation.Infinite
        running: b.visible
    }
    Repeater {
        model: 8
        Rectangle {
            required property int index
            width: b.size * 0.16
            height: width
            radius: width / 2
            color: b.color
            opacity: 0.15 + 0.85 * (index / 7)
            x: b.width / 2 - width / 2 + Math.cos(index * Math.PI / 4) * b.size * 0.38
            y: b.height / 2 - height / 2 + Math.sin(index * Math.PI / 4) * b.size * 0.38
        }
    }
}
