import QtQuick

// The saved playlists: use one, edit its login, remove it, or add another.
// Up / Down choose, Left / Right pick Use, Edit or Remove on the chosen
// playlist, Enter does it (Remove asks first), Esc goes back.
Rectangle {
    id: pl
    anchors.fill: parent
    visible: false
    color: pl.th.bg

    property int fs: 20
    property real cr: 1                 // corner roundness (Settings > Appearance)
    property real pad: 1
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b", faint: "#686873",
                       line: "#34343c", surface: "#26262b", field: "#1b1b1f",
                       accent: "#58a6ff", warn: "#ff8a80"})
    property var rows: backend.playlists
    property int cur: 0             // 0..rows.length-1 a playlist, rows.length: Add
    property int act: 0             // 0 Use, 1 Edit, 2 Remove
    property bool asking: false     // "Remove this playlist?" is showing
    property bool keep: true        // ... and Keep is the chosen answer

    signal addRequested()
    signal editRequested(string pid)
    signal closed()

    onRowsChanged: cur = Math.max(0, Math.min(cur, rows.length))

    function open() {
        cur = 0
        for (var i = 0; i < rows.length; ++i)
            if (rows[i].active) cur = i
        act = 0
        asking = false
        visible = true
        forceActiveFocus()
    }
    function close() {
        visible = false
        closed()
    }
    function reset() { act = 0; asking = false }
    function use(i) {
        backend.switchPlaylist(rows[i].id)
        close()
    }
    function ask() { keep = true; asking = true }
    function removeNow() {
        asking = false
        act = 0
        if (cur < rows.length) backend.removePlaylist(rows[cur].id)
    }
    function activate() {
        if (cur >= rows.length) addRequested()
        else if (act === 0) use(cur)
        else if (act === 1) editRequested(rows[cur].id)
        else ask()
    }

    Keys.onPressed: (e) => {
        var k = e.key
        var ok = k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select
        if (asking) {
            if (k === Qt.Key_Left || k === Qt.Key_Right) keep = !keep
            else if (ok) { if (keep) asking = false; else removeNow() }
            else if (k === Qt.Key_Escape || k === Qt.Key_Back) asking = false
        }
        else if (k === Qt.Key_Up) { cur = Math.max(0, cur - 1); reset() }
        else if (k === Qt.Key_Down) { cur = Math.min(rows.length, cur + 1); reset() }
        else if (k === Qt.Key_Left && cur < rows.length) act = Math.max(0, act - 1)
        else if (k === Qt.Key_Right && cur < rows.length) act = Math.min(2, act + 1)
        else if (k === Qt.Key_Delete && cur < rows.length) { act = 2; ask() }
        else if (ok) activate()
        else if (k === Qt.Key_Escape || k === Qt.Key_Back) close()
        e.accepted = true           // nothing leaks to the screen behind
    }

    MouseArea { anchors.fill: parent }

    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(pl.fs, (pl.height - height) / 2)
        width: Math.min(pl.fs * 40, pl.width * 0.88)
        spacing: pl.fs * 0.4

        Text {
            text: "Playlists"
            font.pixelSize: pl.fs * 1.9
            font.bold: true
            color: pl.th.text
        }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: "These are the playlists of the desktop dopeIPTV app too: removing one here removes it there."
            font.pixelSize: pl.fs * 0.85
            color: pl.th.muted
        }
        Item { width: 1; height: pl.fs * 0.3 }

        ListView {
            id: lv
            width: parent.width
            height: Math.min(count, 7) * (pl.fs * (1.8 + 2.4 * pl.pad) + pl.fs * 0.3 * pl.pad)
            clip: true
            interactive: false
            spacing: pl.fs * 0.3 * pl.pad
            model: pl.rows.length + 1
            currentIndex: pl.cur
            highlightMoveDuration: 0
            delegate: Rectangle {
                id: item
                readonly property bool isAdd: index >= pl.rows.length
                readonly property var p: isAdd ? ({}) : pl.rows[index]
                readonly property bool here: index === pl.cur
                width: lv.width
                height: pl.fs * (1.8 + 2.4 * pl.pad)
                radius: pl.cr * pl.fs * 0.5
                color: here ? pl.th.accent : pl.th.surface

                MouseArea {
                    anchors.fill: parent
                    onClicked: { pl.cur = index; pl.reset(); if (item.isAdd) pl.addRequested() }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    x: pl.fs * 1.2
                    visible: !item.isAdd
                    Text {
                        text: item.p.name || ""
                        font.pixelSize: pl.fs * 1.25
                        font.bold: true
                        color: item.here ? pl.th.bg : pl.th.text
                    }
                    Text {
                        text: (item.p.kindName || "") + (item.p.where ? "   •   " + item.p.where : "")
                              + (item.p.active ? "   •   in use" : "")
                        font.pixelSize: pl.fs * 0.85
                        color: item.here ? pl.th.bg : pl.th.muted
                    }
                }
                Text {
                    visible: item.isAdd
                    anchors.verticalCenter: parent.verticalCenter
                    x: pl.fs * 1.2
                    text: "+  Add a playlist"
                    font.pixelSize: pl.fs * 1.25
                    font.bold: true
                    color: item.here ? pl.th.bg : pl.th.text
                }
                Row {
                    visible: item.here && !item.isAdd
                    anchors.right: parent.right
                    anchors.rightMargin: pl.fs
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: pl.fs * 0.5
                    Repeater {
                        model: ["Use", "Edit", "Remove"]
                        Rectangle {
                            width: pl.fs * (modelData === "Remove" ? 5.8 : 4.4)
                            height: pl.fs * 2.2
                            radius: height / 2
                            color: pl.act === index ? pl.th.bg : "transparent"
                            border.width: 2
                            border.color: pl.th.bg
                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                font.pixelSize: pl.fs
                                font.bold: true
                                color: pl.act === index ? (index === 2 ? pl.th.warn : pl.th.accent)
                                                        : pl.th.bg
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: { pl.act = index; pl.activate() }
                            }
                        }
                    }
                }
            }
        }
        Text {
            visible: pl.rows.length === 0
            text: "No playlists saved."
            font.pixelSize: pl.fs
            color: pl.th.muted
        }
    }

    Rectangle {
        id: askBox
        visible: pl.asking
        anchors.fill: parent
        color: "#cc000000"
        z: 5
        MouseArea { anchors.fill: parent }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(pl.fs * 30, pl.width * 0.8)
            height: pl.fs * 11
            radius: pl.cr * pl.fs * 0.8
            color: pl.th.surface
            border.width: 1
            border.color: pl.th.line
            Column {
                anchors.centerIn: parent
                width: parent.width - pl.fs * 3
                spacing: pl.fs * 0.8
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: "Remove \u201c" + (pl.cur < pl.rows.length ? pl.rows[pl.cur].name : "") + "\u201d?"
                    font.pixelSize: pl.fs * 1.5
                    font.bold: true
                    color: pl.th.text
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: "The playlist is deleted, in the desktop dopeIPTV app too. You can add it again later."
                    font.pixelSize: pl.fs * 0.9
                    color: pl.th.muted
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: pl.fs
                    Rectangle {
                        width: pl.fs * 8; height: pl.fs * 2.8; radius: pl.cr * pl.fs * 0.5
                        color: pl.keep ? pl.th.accent : pl.th.field
                        Text { anchors.centerIn: parent; text: "Keep it"; font.pixelSize: pl.fs * 1.1
                               font.bold: true; color: pl.keep ? pl.th.bg : pl.th.text }
                        MouseArea { anchors.fill: parent; onClicked: pl.asking = false }
                    }
                    Rectangle {
                        width: pl.fs * 8; height: pl.fs * 2.8; radius: pl.cr * pl.fs * 0.5
                        color: pl.keep ? pl.th.field : pl.th.warn
                        Text { anchors.centerIn: parent; text: "Remove"; font.pixelSize: pl.fs * 1.1
                               font.bold: true; color: pl.keep ? pl.th.text : pl.th.bg }
                        MouseArea { anchors.fill: parent; onClicked: pl.removeNow() }
                    }
                }
            }
        }
    }
}
