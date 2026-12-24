import QtQuick
import QtQuick.Effects

// A backdrop picture that cross-fades from the one before it. The old picture stays until
// the new one has loaded, so moving along a row never blinks to black, and a title with no
// picture clears it after a moment. Only the picture fades: any dark fade laid over it for
// the text is separate. Instant with Animations off.
Item {
    id: bk
    property string source: ""
    property real shown: 1
    property int fillMode: Image.PreserveAspectCrop
    property int verticalAlignment: Image.AlignTop
    property var cur: null              // the picture showing
    property var pend: null             // the one loading
    property real radius: 0             // rounded corners, as the Rounded corners setting

    layer.enabled: radius > 0
    layer.effect: MultiEffect {
        maskEnabled: true
        maskSource: bkMask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }
    Item {
        id: bkMask
        visible: false
        width: bk.width
        height: bk.height
        layer.enabled: true
        Rectangle { anchors.fill: parent; radius: bk.radius }
    }

    function load(s) {
        if (s === "") { pend = null; clearTimer.restart(); return }
        clearTimer.stop()
        if (cur && String(cur.source) === s) { pend = null; return }
        var n = (cur === a) ? b : a
        pend = n
        n.source = s
        if (n.status === Image.Ready) promote(n)
    }
    function promote(n) {
        if (pend !== n) return
        pend = null
        var old = cur
        cur = n
        n.opacity = shown
        if (old) old.opacity = 0
    }
    onSourceChanged: load(source)
    Component.onCompleted: load(source)
    Timer {
        id: clearTimer
        interval: 350
        onTriggered: { if (bk.cur) bk.cur.opacity = 0; bk.cur = null }
    }
    Image {
        id: a
        anchors.fill: parent
        asynchronous: true
        fillMode: bk.fillMode
        verticalAlignment: bk.verticalAlignment
        opacity: 0
        onStatusChanged: if (status === Image.Ready) bk.promote(a)
        Behavior on opacity { enabled: backend.motionOn; NumberAnimation { duration: 450; easing.type: Easing.OutCubic } }
    }
    Image {
        id: b
        anchors.fill: parent
        asynchronous: true
        fillMode: bk.fillMode
        verticalAlignment: bk.verticalAlignment
        opacity: 0
        onStatusChanged: if (status === Image.Ready) bk.promote(b)
        Behavior on opacity { enabled: backend.motionOn; NumberAnimation { duration: 450; easing.type: Easing.OutCubic } }
    }
}
