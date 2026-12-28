import QtQuick

// The first-launch splash: the logo and a word while the menus behind it get built. Made in Main.qml with  app: root.
Rectangle {
    id: splash
    property var app            // Main.qml's root item (colours, sizes, motion)
    anchors.fill: parent
    z: 60
    color: app.th.bg
    opacity: (app.booted && app.settled && !backend.guideHold) ? 0 : 1
    visible: opacity > 0
    Behavior on opacity { enabled: app.motion; NumberAnimation { duration: 450 } }
    MouseArea { anchors.fill: parent; onClicked: backend.releaseGuideHold() }      // a click stops waiting for the guide
    Column {
        anchors.centerIn: parent
        spacing: app.fs * 1.4
        Logo {
            anchors.horizontalCenter: parent.horizontalCenter
            width: app.fs * 8
            height: width
            body: app.th.accent
            ink: app.th.bg
            dx: -1; dy: 23                 // nudged left and down so the A sits centred over the text
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            Text {
                text: "Armchair"
                font.pixelSize: app.fs * 3
                font.bold: true
                color: app.th.text
            }
            Text {
                text: "IPTV"
                font.pixelSize: app.fs * 3
                color: app.th.accent
            }
        }
        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: app.fs * 3
            height: width
            Canvas {
                id: ring
                anchors.fill: parent
                onPaint: {
                    var c = getContext("2d")
                    c.reset()
                    c.lineWidth = width * 0.1
                    c.lineCap = "round"
                    c.strokeStyle = app.th.accent
                    c.beginPath()
                    c.arc(width / 2, height / 2, width * 0.4, 0, Math.PI * 1.5)
                    c.stroke()
                }
                RotationAnimator on rotation {
                    from: 0; to: 360; duration: 900
                    loops: Animation.Infinite
                    running: splash.visible
                }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: app.booted && backend.problem === "" ? (backend.guideHold ? "Updating the TV guide..." : "Getting things ready...") : backend.status      // not the first list's size
            font.pixelSize: app.fs
            color: app.th.muted
        }
    }
}
