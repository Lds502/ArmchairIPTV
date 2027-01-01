import QtQuick

// A newer version: says what it is and asks. Yes downloads it, checks it and installs it; the dialog then shows the progress.
// Up / Down choose, Enter picks, Esc closes (or cancels the download).
Rectangle {
    id: ud
    anchors.fill: parent
    visible: backend.updateShown
    color: "#aa000000"

    property int fs: 20
    property real cr: 1
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b",
                       surface: "#26262b", accent: "#58a6ff"})
    property var rows: backend.updateRows
    property int cur: 0
    property bool busy: backend.updateFraction >= 0

    signal closed()

    onVisibleChanged: {
        if (visible) { cur = 0; forceActiveFocus() }
        else closed()
    }
    onRowsChanged: if (cur >= rows.length) cur = Math.max(0, rows.length - 1)

    function pick(i) {
        if (i < 0 || i >= rows.length) return
        backend.updateAction(rows[i].id)
    }
    function leave() {
        for (var i = 0; i < rows.length; i++)
            if (rows[i].id === "later" || rows[i].id === "cancel") { backend.updateAction(rows[i].id); return }
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: ud.leave() }

    Keys.onPressed: (e) => {
        var k = e.key
        if (k === Qt.Key_Up) { if (rows.length) cur = cur <= 0 ? rows.length - 1 : cur - 1 }
        else if (k === Qt.Key_Down) { if (rows.length) cur = cur >= rows.length - 1 ? 0 : cur + 1 }
        else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select) pick(cur)
        else if (k === Qt.Key_Escape || k === Qt.Key_Back || k === Qt.Key_Menu || k === Qt.Key_Left) leave()
        e.accepted = true
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(ud.width * 0.8, ud.fs * 34)
        height: head.height + body.height + bar.height + list.height + ud.fs * 3.2
        radius: ud.cr * ud.fs * 0.8
        color: ud.th.bg
        border.color: ud.th.accent
        border.width: 2
        MouseArea { anchors.fill: parent }          // a click inside the card does not close it

        Text {
            id: head
            x: ud.fs
            y: ud.fs
            width: parent.width - ud.fs * 2
            text: backend.updateTitle
            wrapMode: Text.Wrap
            font.pixelSize: ud.fs * 1.2
            font.bold: true
            color: ud.th.text
        }
        Text {
            id: body
            x: ud.fs
            y: head.y + head.height + ud.fs * 0.6
            width: parent.width - ud.fs * 2
            text: backend.updateText
            wrapMode: Text.Wrap
            maximumLineCount: 12
            elide: Text.ElideRight
            font.pixelSize: ud.fs
            color: ud.th.muted
        }
        Rectangle {                                  // the download's progress
            id: bar
            x: ud.fs
            y: body.y + body.height + ud.fs * 0.6
            width: parent.width - ud.fs * 2
            height: ud.busy ? ud.fs * 0.6 : 0
            visible: ud.busy
            radius: height / 2
            color: ud.th.surface
            Rectangle {
                width: parent.width * Math.max(0, Math.min(1, backend.updateFraction))
                height: parent.height
                radius: parent.radius
                color: ud.th.accent
            }
        }
        Column {
            id: list
            x: ud.fs
            y: bar.y + bar.height + ud.fs * 0.8
            width: parent.width - ud.fs * 2
            spacing: ud.fs * 0.25
            Repeater {
                model: ud.rows
                delegate: Rectangle {
                    width: list.width
                    height: ud.fs * 2.4
                    radius: ud.cr * ud.fs * 0.4
                    color: ud.cur === index ? ud.th.accent : ud.th.surface
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: ud.fs * 0.8
                        width: parent.width - ud.fs * 1.6
                        elide: Text.ElideRight
                        text: modelData.label
                        font.pixelSize: ud.fs * 1.1
                        font.bold: ud.cur === index
                        color: ud.cur === index ? ud.th.bg : ud.th.text
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        onEntered: ud.cur = index
                        onClicked: ud.pick(index)
                    }
                }
            }
        }
    }
}
