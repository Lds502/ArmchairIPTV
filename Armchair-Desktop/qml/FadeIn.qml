import QtQuick

// Drop one inside any item: that item fades in each time it becomes visible.
// Off (active: false) it does nothing, so it costs a slow machine nothing.
Item {
    id: f
    property Item target: parent
    property bool active: true
    property int duration: 280
    width: 0
    height: 0
    Connections {
        target: f.target
        function onVisibleChanged() {
            if (f.target.visible && f.active) anim.restart()
        }
    }
    ParallelAnimation {                 // fades up and grows from a little smaller
        id: anim
        NumberAnimation { target: f.target; property: "opacity"; from: 0; to: 1
                          duration: f.duration; easing.type: Easing.OutCubic }
        NumberAnimation { target: f.target; property: "scale"; from: 0.94; to: 1
                          duration: f.duration; easing.type: Easing.OutBack; easing.overshoot: 1.2 }
    }
}
