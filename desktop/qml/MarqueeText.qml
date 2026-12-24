import QtQuick

// One line of text that, while `running` and too long for its width, scrolls along like a ticker at a
// steady speed (a second copy follows the first, so it carries on round without jumping back).
// Otherwise it is cut off with "..." as usual. Still with Animations off.
// The moving strip is drawn once and slid along by an animator on the render thread, so it stays
// smooth even while the rest of the app is busy (loading lists on first launch).
Item {
    id: mq
    property string text: ""
    property bool running: false
    property real pixelSize: 14
    property bool bold: false
    property color color: "white"
    readonly property bool scrolling: running && backend.motionOn && probe.implicitWidth > width + 1
    readonly property real gap: pixelSize * 3
    // One slide covers `copies` repeats of the text rather than one, so the point where it starts over
    // (which has to wait for the window thread, and showed as a stop and a jump) comes up rarely instead
    // of once a lap. Every repeat sits one `period` apart, so the picture after the slide is the one before.
    readonly property real period: probe.implicitWidth + gap
    readonly property int copies: scrolling ? Math.max(2, Math.min(40, Math.floor(8000 / Math.max(1, period)))) : 1
    height: probe.implicitHeight
    clip: true

    Text {                      // the same text unshortened, to measure it
        id: probe
        visible: false
        text: mq.text
        font.pixelSize: mq.pixelSize
        font.bold: mq.bold
    }
    Item {
        id: strip
        x: 0
        width: mq.period * mq.copies
        height: mq.height
        layer.enabled: mq.scrolling
        Text {
            width: mq.scrolling ? probe.implicitWidth : mq.width
            text: mq.text
            elide: mq.scrolling ? Text.ElideNone : Text.ElideRight
            font.pixelSize: mq.pixelSize
            font.bold: mq.bold
            color: mq.color
        }
        Repeater {              // the copies that follow
            model: mq.scrolling ? mq.copies - 1 : 0
            Text {
                x: (index + 1) * mq.period
                text: mq.text
                font.pixelSize: mq.pixelSize
                font.bold: mq.bold
                color: mq.color
            }
        }
    }
    SequentialAnimation {
        running: mq.scrolling
        onRunningChanged: if (!running) strip.x = 0
        PauseAnimation { duration: 900 }                        // a beat to start reading, once
        XAnimator {
            target: strip
            from: 0
            to: -(mq.copies - 1) * mq.period                    // then a copy is exactly where the text began
            duration: (mq.copies - 1) * mq.period * 16          // about 60 px a second, steady
            easing.type: Easing.Linear
            loops: Animation.Infinite
        }
    }
}
