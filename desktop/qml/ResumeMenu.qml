import QtQuick

// Continue watching: a film with a saved position asks where to start.
// Up / Down choose, Enter picks, Esc or Left closes.
Rectangle {
    id: rm
    anchors.fill: parent
    visible: false
    color: "#aa000000"

    property int fs: 20
    property real cr: 1
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b",
                       surface: "#26262b", accent: "#58a6ff"})
    property int item: -1
    property string title: ""
    property var rows: []
    property int cur: 0
    property bool episode: false            // the choice is for an episode of the open show, not for a film in the grid

    signal closed()

    function open(index, name, options, forEpisode) {
        episode = !!forEpisode
        item = index
        title = name
        rows = options
        cur = 0
        visible = true
        forceActiveFocus()
    }
    function close() { visible = false; closed() }
    function pick(i) {
        if (i < 0 || i >= rows.length) return
        var id = rows[i].id
        var n = item
        close()
        if (episode) backend.playEpisodeFrom(n, id)
        else backend.playItemFrom(n, id)
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: rm.close() }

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
        width: Math.min(rm.width * 0.8, rm.fs * 30)
        height: head.height + list.height + rm.fs * 2.4
        radius: rm.cr * rm.fs * 0.8
        color: rm.th.bg
        border.color: rm.th.accent
        border.width: 2

        Text {
            id: head
            x: rm.fs
            y: rm.fs
            width: parent.width - rm.fs * 2
            text: rm.title
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
            font.pixelSize: rm.fs * 1.2
            font.bold: true
            color: rm.th.text
        }
        Column {
            id: list
            x: rm.fs
            y: head.y + head.height + rm.fs * 0.6
            width: parent.width - rm.fs * 2
            spacing: rm.fs * 0.25
            Repeater {
                model: rm.rows
                delegate: Rectangle {
                    width: list.width
                    height: rm.fs * 2.4
                    radius: rm.cr * rm.fs * 0.4
                    color: rm.cur === index ? rm.th.accent : rm.th.surface
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: rm.fs * 0.8
                        width: parent.width - rm.fs * 1.6
                        elide: Text.ElideRight
                        text: modelData.label
                        font.pixelSize: rm.fs * 1.1
                        font.bold: rm.cur === index
                        color: rm.cur === index ? rm.th.bg : rm.th.text
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        onEntered: rm.cur = index
                        onClicked: rm.pick(index)
                    }
                }
            }
        }
    }
}
