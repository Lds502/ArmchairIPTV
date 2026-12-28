import QtQuick
import Armchair 1.0

// Only loaded when the embedded player is in use (Main.qml checks), so a
// setup without MpvVideo still starts. With a video scale below 1 the video
// is drawn into a smaller buffer and stretched to fill, which a slow
// graphics chip finds much cheaper.
Item {
    id: vs
    signal failed(string message)
    property bool hold: false           // true while menus slide over: no new picture is drawn
    readonly property real s: Math.min(1, Math.max(0.25, backend.videoScale))

    MpvVideo {
        width: vs.width * vs.s
        height: vs.height * vs.s
        hold: vs.hold
        scale: 1 / vs.s
        transformOrigin: Item.TopLeft
        onFailed: (m) => vs.failed(m)
    }
}
