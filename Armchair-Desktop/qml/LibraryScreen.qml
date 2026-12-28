import QtQuick

// A plain list of things to play: where you left off, or your recordings.
//   Up / Down / PageUp / PageDown / Home / End move, Enter plays,
//   Delete removes (press it twice to confirm), the Menu key opens
//   the options for the row, Esc or Back closes.
Rectangle {
    id: lib
    anchors.fill: parent
    visible: false
    color: lib.th.bg

    property int fs: 20
    property real cr: 1
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b", faint: "#686873",
                       line: "#34343c", surface: "#26262b", accent: "#58a6ff",
                       warn: "#ff8a80", cell: "#1c1c20"})

    property string mode: "continue"            // "continue" or "recordings"
    property var rows: []
    property int cur: 0
    property bool confirm: false
    property string note: ""
    property bool menuOn: false                 // the options list
    property var opts: []
    property int mcur: 0
    property string armed: ""                   // a delete waiting for its second press

    signal closed()
    signal played()
    property bool comeBack: false               // a recording or film from this list is playing: the list comes back when it stops
    property int backCur: 0
    function reopen() {
        comeBack = false
        var c = backCur
        open(mode)
        cur = Math.max(0, Math.min(c, rows.length - 1))
    }

    readonly property string heading: mode === "recordings" ? "My recordings" : "Continue watching"
    readonly property string empty: mode === "recordings"
        ? "No recordings yet. Press Record while a channel plays and it will appear here."
        : "Nothing to continue. Films, episodes and recordings you stop part way through show up here."

    function open(m) {
        mode = m
        reload()
        cur = 0
        confirm = false
        visible = true
        forceActiveFocus()
    }
    function reload() {
        rows = backend.libraryRows(mode)
        note = backend.libraryNote(mode)
        if (cur >= rows.length) cur = Math.max(0, rows.length - 1)
    }
    function close() { visible = false; confirm = false; menuOn = false; closed() }
    function openMenu() {
        if (mode !== "recordings" || rows.length === 0) return
        opts = backend.libraryOptions(mode, rows[cur].id)
        mcur = 0
        armed = ""
        menuOn = true
    }
    function choose(i) {
        if (i < 0 || i >= opts.length) return
        var o = opts[i]
        if (o.danger && armed !== o.id) { armed = o.id; return }    // press again
        menuOn = false
        armed = ""
        if (o.id === "play") play(cur)
        else if (o.id === "start") {
            if (backend.libraryPlayStart(mode, rows[cur].id)) { close(); played() }
            else reload()
        }
        else if (o.id === "delete") remove(cur)
        else { backend.libraryPrune(o.id); reload() }
    }
    function menuKey(k) {
        var n = opts.length
        if (k === Qt.Key_Up) { mcur = mcur <= 0 ? n - 1 : mcur - 1; armed = "" }
        else if (k === Qt.Key_Down) { mcur = mcur >= n - 1 ? 0 : mcur + 1; armed = "" }
        else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select
                 || k === Qt.Key_Space) choose(mcur)
        else if (k === Qt.Key_Escape || k === Qt.Key_Back || k === Qt.Key_Left
                 || k === Qt.Key_Menu || k === Qt.Key_ContextMenu || k === Qt.Key_Info
                 || k === Qt.Key_F) { menuOn = false; armed = "" }
    }
    function play(i) {
        if (i < 0 || i >= rows.length) return
        var id = rows[i].id
        if (backend.libraryPlay(mode, id)) { close(); played() }
        else reload()
    }
    function remove(i) {
        if (i < 0 || i >= rows.length) return
        backend.libraryRemove(mode, rows[i].id)
        confirm = false
        reload()
    }

    Keys.onPressed: (e) => {
        var k = e.key
        var n = rows.length
        if (menuOn) { menuKey(k); e.accepted = true; return }
        if ((k === Qt.Key_Menu || k === Qt.Key_ContextMenu || k === Qt.Key_Info
             || k === Qt.Key_F)      // the Fire remote's Menu button sends Ctrl+F
                && mode === "recordings") openMenu()
        else if (k === Qt.Key_Delete || k === Qt.Key_Menu || k === Qt.Key_Backspace) {
            if (n > 0) { if (confirm) remove(cur); else confirm = true }
        } else {
            confirm = false
            if (k === Qt.Key_Up) cur = n === 0 ? 0 : (cur <= 0 ? n - 1 : cur - 1)
            else if (k === Qt.Key_Down) cur = n === 0 ? 0 : (cur >= n - 1 ? 0 : cur + 1)
            else if (k === Qt.Key_PageUp) cur = Math.max(0, cur - 6)
            else if (k === Qt.Key_PageDown) cur = Math.min(Math.max(0, n - 1), cur + 6)
            else if (k === Qt.Key_Home) cur = 0
            else if (k === Qt.Key_End) cur = Math.max(0, n - 1)
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select
                     || k === Qt.Key_Space) play(cur)
            else if (k === Qt.Key_Right && mode === "recordings") openMenu()
            else if (k === Qt.Key_Right) play(cur)
            else if (k === Qt.Key_Escape || k === Qt.Key_Back || k === Qt.Key_Left) close()
            else if (k !== Qt.Key_Control && k !== Qt.Key_Alt && k !== Qt.Key_Shift
                     && k !== Qt.Key_Meta) backend.keyLog(k, "recordings")
        }
        e.accepted = true
    }

    Text {
        id: title
        x: lib.fs * 3
        y: lib.fs * 2
        text: lib.heading
        font.pixelSize: lib.fs * 1.9
        font.bold: true
        color: lib.th.text
    }
    Text {
        id: sub
        x: lib.fs * 3
        anchors.top: title.bottom
        anchors.topMargin: lib.fs * 0.3
        width: parent.width - lib.fs * 6
        text: lib.note
        elide: Text.ElideMiddle
        font.pixelSize: lib.fs * 0.95
        color: lib.th.muted
    }

    ListView {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: sub.bottom
        anchors.topMargin: lib.fs * 1.2
        anchors.bottom: parent.bottom
        anchors.bottomMargin: lib.fs * 1.2
        anchors.leftMargin: lib.fs * 3
        anchors.rightMargin: lib.fs * 3
        clip: true
        spacing: lib.fs * 0.35
        model: lib.rows
        currentIndex: lib.cur
        onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
        delegate: Rectangle {
            required property int index
            required property var modelData
            readonly property bool sel: index === lib.cur
            width: list.width
            height: lib.fs * 3.6
            radius: lib.cr * lib.fs * 0.5
            color: sel ? lib.th.accent : lib.th.cell
            Column {
                anchors.verticalCenter: parent.verticalCenter
                x: lib.fs * 1.1
                width: parent.width - lib.fs * 2.2 - (chip.visible ? chip.width + lib.fs * 0.6 : 0)
                spacing: lib.fs * 0.2
                Text {
                    width: parent.width
                    text: modelData.title
                    elide: Text.ElideRight
                    font.pixelSize: lib.fs * 1.25
                    font.bold: true
                    color: sel ? lib.th.bg : lib.th.text
                }
                Text {
                    width: parent.width
                    text: (sel && lib.confirm) ? "Press Delete again to remove it" : modelData.sub
                    elide: Text.ElideRight
                    font.pixelSize: lib.fs * 0.9
                    color: (sel && lib.confirm) ? lib.th.warn : (sel ? lib.th.bg : lib.th.muted)
                }
            }
            Rectangle {                         // where to manage it
                id: chip
                visible: sel && lib.mode === "recordings"
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: lib.fs * 0.9
                width: chipText.width + lib.fs * 1.6
                height: lib.fs * 2.1
                radius: height / 2
                color: lib.th.bg
                Text {
                    id: chipText
                    anchors.centerIn: parent
                    text: "Options  \u25b6"
                    font.pixelSize: lib.fs * 0.95
                    font.bold: true
                    color: lib.th.text
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { lib.cur = index; lib.openMenu() }
                }
            }
            Rectangle {                         // how far you had got
                visible: modelData.progress > 0
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.leftMargin: lib.fs * 0.6
                height: Math.max(3, lib.fs * 0.18)
                width: (parent.width - lib.fs * 1.2) * Math.min(1, modelData.progress)
                radius: height / 2
                color: sel ? lib.th.bg : lib.th.accent
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: (m) => {
                    lib.cur = index
                    if (m.button === Qt.RightButton) lib.confirm = !lib.confirm
                    else if (lib.confirm) lib.remove(index)
                    else lib.play(index)
                }
            }
        }
    }

    Text {
        visible: lib.rows.length === 0
        anchors.centerIn: parent
        width: parent.width * 0.6
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: lib.empty
        font.pixelSize: lib.fs * 1.2
        color: lib.th.muted
    }

    Rectangle {                                 // options for the selected recording
        visible: lib.menuOn
        anchors.fill: parent
        color: "#b0000000"
        MouseArea { anchors.fill: parent; onClicked: { lib.menuOn = false; lib.armed = "" } }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(parent.width * 0.8, lib.fs * 28)
            height: optCol.height + lib.fs * 3
            radius: lib.cr * lib.fs * 0.6
            color: lib.th.surface
            Column {
                id: optCol
                anchors.centerIn: parent
                width: parent.width - lib.fs * 2
                spacing: lib.fs * 0.35
                Text {
                    width: parent.width
                    text: lib.rows.length > lib.cur ? lib.rows[lib.cur].title : ""
                    elide: Text.ElideRight
                    font.pixelSize: lib.fs * 1.1
                    font.bold: true
                    color: lib.th.muted
                }
                Repeater {
                    model: lib.opts
                    Rectangle {
                        required property int index
                        required property var modelData
                        readonly property bool sel: index === lib.mcur
                        readonly property bool ask: sel && lib.armed === modelData.id
                        width: optCol.width
                        height: lib.fs * 2.8
                        radius: lib.cr * lib.fs * 0.4
                        color: ask ? lib.th.warn : (sel ? lib.th.accent : "transparent")
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            x: lib.fs * 0.9
                            width: parent.width - lib.fs * 1.8
                            elide: Text.ElideRight
                            text: ask ? "Press OK again to confirm" : modelData.label
                            font.pixelSize: lib.fs * 1.1
                            color: sel ? lib.th.bg : (modelData.danger ? lib.th.warn : lib.th.text)
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { lib.mcur = index; lib.choose(index) }
                        }
                    }
                }
            }
        }
    }
}
