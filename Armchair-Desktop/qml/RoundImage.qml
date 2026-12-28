import QtQuick
import QtQuick.Window

// A picture with rounded corners, filling its box. A Rectangle's clip: true cuts at its square bounds, not at its rounded
// corners, so a shader rounds the picture as it draws it: one draw each, no off-screen copies.
Item {
    id: ri
    property alias source: img.source
    property alias fillMode: img.fillMode
    property alias asynchronous: img.asynchronous
    property alias cache: img.cache
    property alias sourceSize: img.sourceSize
    property alias status: img.status
    property real radius: 0
    property bool fadeIn: true              // false: a picture that arrives (or comes back from the cache) just appears; used where a list is rebuilt on every key press
    property bool topOnly: false            // round only the top corners (a card with its caption below)

    Image {
        id: img
        anchors.fill: parent
        visible: ri.radius <= 0
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
        opacity: (backend.motionOn && ri.fadeIn) ? 0 : 1
        transformOrigin: Item.Center
        // The picture eases in when it arrives (also when it was already cached): it fades up
        // and settles from slightly large. Nothing runs with Animations off.
        function reveal() {
            if (backend.motionOn && ri.fadeIn) { opacity = 0; scale = 1.12; arrive.restart() }
            else { opacity = 1; scale = 1 }
        }
        onStatusChanged: if (status === Image.Ready) reveal()
        Component.onCompleted: if (status === Image.Ready) reveal()
        ParallelAnimation {
            id: arrive
            NumberAnimation { target: img; property: "opacity"; to: 1; duration: 380; easing.type: Easing.OutCubic }
            NumberAnimation { target: img; property: "scale"; to: 1; duration: 480; easing.type: Easing.OutCubic }
        }
    }
    ShaderEffect {
        anchors.fill: parent
        visible: ri.radius > 0 && img.status === Image.Ready
        opacity: img.opacity
        property var source: ri.radius > 0 ? img : null
        property real radius: Math.min(ri.radius, ri.width / 2, ri.height / 2)
        property real below: ri.topOnly ? ri.radius : 0
        property real dpr: Screen.devicePixelRatio
        property size size: Qt.size(width, height)
        property size part: Qt.size(width / Math.max(1, img.paintedWidth * img.scale), height / Math.max(1, img.paintedHeight * img.scale))
        fragmentShader: "round.frag.qsb"
    }
}
