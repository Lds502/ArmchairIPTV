import QtQuick

// The whole description of a film or show on one screen (Up past the sort bar, then Enter). Made in Main.qml with  app: root  and  navItem: nav.
Rectangle {
    id: detailsFull
    property var app            // Main.qml's root item (colours, sizes, motion)
    property var navItem        // the key handler that takes the focus back when this closes
    anchors.fill: parent
    z: 77
    visible: false
    color: app.th.bg
    readonly property var d: backend.detail || ({})
    function open() { visible = true; forceActiveFocus() }
    function close() { visible = false; navItem.forceActiveFocus() }
    FadeIn { active: app.motion }
    Keys.onPressed: (e) => {
        e.accepted = true
        if (e.key === Qt.Key_Down) fl.contentY = Math.min(Math.max(0, fl.contentHeight - fl.height), fl.contentY + app.fs * 3)
        else if (e.key === Qt.Key_Up) fl.contentY = Math.max(0, fl.contentY - app.fs * 3)
        else close()
    }
    Flickable {
        id: fl
        x: app.fs * 3
        y: app.fs * 2
        width: parent.width - app.fs * 6
        height: parent.height - app.fs * 4
        contentHeight: fcol.height
        clip: true
        Column {
            id: fcol
            width: Math.min(parent.width, app.fs * 60)
            spacing: app.fs * 0.9
            Text {
                width: parent.width
                text: detailsFull.d.title ? detailsFull.d.title : ""
                wrapMode: Text.Wrap
                font.pixelSize: app.fs * 2.2
                font.bold: true
                color: app.th.text
            }
            Text {
                text: [detailsFull.d.rating ? "\u2605 " + detailsFull.d.rating : "", detailsFull.d.year, detailsFull.d.duration, detailsFull.d.genre]
                      .filter(function (x) { return !!x }).join("   \u2022   ")
                font.pixelSize: app.fs * 1.2
                color: app.th.text2
            }
            Text {
                width: parent.width
                visible: !!detailsFull.d.cast
                text: "Cast:   " + (detailsFull.d.cast ? detailsFull.d.cast : "")
                wrapMode: Text.Wrap
                font.pixelSize: app.fs * 1.2
                color: app.th.text2
            }
            Text {
                width: parent.width
                visible: !!detailsFull.d.director
                text: "Director:   " + (detailsFull.d.director ? detailsFull.d.director : "")
                wrapMode: Text.Wrap
                font.pixelSize: app.fs * 1.2
                color: app.th.text2
            }
            Text {
                width: parent.width
                text: detailsFull.d.plot ? detailsFull.d.plot : ""
                wrapMode: Text.Wrap
                font.pixelSize: app.fs * 1.3
                lineHeight: 1.15
                color: app.th.text
            }
        }
    }
}
