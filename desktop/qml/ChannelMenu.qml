import QtQuick

// The guide's channel menu (right mouse button, or the Menu key): which
// favourite lists this channel is in.  Up / Down choose, Enter ticks or
// unticks, Esc or Menu closes.
Rectangle {
    id: cm
    anchors.fill: parent
    visible: false
    color: "#aa000000"

    property int fs: 20
    property real cr: 1
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b",
                       surface: "#26262b", accent: "#58a6ff"})
    property int channel: -1
    property string title: ""
    property var rows: []
    property int cur: 0

    signal closed()

    function open(index, name) {
        channel = index
        title = name
        rows = backend.channelFavRows(index)
        cur = 0
        visible = true
        forceActiveFocus()
    }
    function close() { visible = false; closed() }
    function pick(i) {
        if (i < 0 || i >= rows.length) return
        backend.channelFavPick(channel, rows[i].id)
        close()
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: cm.close() }

    Keys.onPressed: (e) => {
        var k = e.key
        if (k === Qt.Key_Up) cur = cur <= 0 ? rows.length - 1 : cur - 1
        else if (k === Qt.Key_Down) cur = cur >= rows.length - 1 ? 0 : cur + 1
        else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select
                 || k === Qt.Key_Right) pick(cur)
        else if (k === Qt.Key_Escape || k === Qt.Key_Back || k === Qt.Key_Menu
                 || k === Qt.Key_Left) close()
        e.accepted = true
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(cm.width * 0.8, cm.fs * 26)
        height: head.height + list.height + cm.fs * 2.4
        radius: cm.cr * cm.fs * 0.8
        color: cm.th.bg
        border.color: cm.th.accent
        border.width: 2

        Text {
            id: head
            x: cm.fs
            y: cm.fs
            width: parent.width - cm.fs * 2
            text: "Favourites: " + cm.title
            elide: Text.ElideRight
            font.pixelSize: cm.fs * 1.2
            font.bold: true
            color: cm.th.text
        }
        Column {
            id: list
            x: cm.fs
            y: head.y + head.height + cm.fs * 0.6
            width: parent.width - cm.fs * 2
            spacing: cm.fs * 0.25
            Repeater {
                model: cm.rows
                delegate: Rectangle {
                    width: list.width
                    height: cm.fs * 2.4
                    radius: cm.cr * cm.fs * 0.4
                    color: cm.cur === index ? cm.th.accent : cm.th.surface
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: cm.fs * 0.8
                        width: parent.width - cm.fs * 1.6
                        elide: Text.ElideRight
                        text: (modelData.on ? "★  " : "☆  ") + modelData.label
                        font.pixelSize: cm.fs * 1.1
                        font.bold: modelData.on
                        color: cm.cur === index ? cm.th.bg : cm.th.text
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        onEntered: cm.cur = index
                        onClicked: cm.pick(index)
                    }
                }
            }
        }
    }
}
