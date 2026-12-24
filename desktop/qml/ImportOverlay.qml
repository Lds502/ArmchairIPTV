import QtQuick

// The first time a playlist is opened: its channels, films, shows and guide are fetched and kept, with a bar showing how far it has got.
// Enter, Esc or a click on Skip carries on without waiting (what is left is fetched as you browse). Same colours as the other screens.
Rectangle {
    id: ov
    anchors.fill: parent
    color: ov.th.bg
    visible: ov.active
    focus: ov.active

    property bool active: false
    property string text: ""
    property real fraction: 0
    property real fs: 20
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b", faint: "#686873",
                       line: "#34343c", surface: "#26262b", field: "#1b1b1f", accent: "#58a6ff"})
    signal skipped()

    onActiveChanged: if (active) forceActiveFocus()
    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back || e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Space) {
            ov.skipped()
            e.accepted = true
        } else {
            e.accepted = true           // nothing behind this screen takes a key while it is up
        }
    }
    MouseArea { anchors.fill: parent; hoverEnabled: true }      // and no clicks either

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width * 0.7, ov.fs * 30)
        spacing: ov.fs * 0.9

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: "Setting up your playlist"
            color: ov.th.text
            font.pixelSize: ov.fs * 1.7
            font.bold: true
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: ov.text
            color: ov.th.muted
            font.pixelSize: ov.fs * 1.05
            elide: Text.ElideRight
        }
        Rectangle {
            width: parent.width
            height: ov.fs * 0.6
            radius: height / 2
            color: ov.th.surface
            Rectangle {
                width: Math.max(parent.height, parent.width * ov.fraction)
                height: parent.height
                radius: height / 2
                color: ov.th.accent
                Behavior on width { NumberAnimation { duration: 250 } }
            }
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: "Skip (Enter)"
            color: ov.th.accent
            font.pixelSize: ov.fs
            MouseArea { anchors.fill: parent; anchors.margins: -ov.fs * 0.5; onClicked: ov.skipped() }
        }
    }
}
