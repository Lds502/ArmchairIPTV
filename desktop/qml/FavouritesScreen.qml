import QtQuick

// Manage favourites with a remote or keyboard.
//   Left column: your lists.  Right column: the channels in the chosen list.
//   Lists:     Up / Down choose, Right or Enter opens it,
//              N (Blue) new list, R rename, Delete removes the list.
//   Channels:  Up / Down move, Enter picks a channel up and Up / Down put it
//              where you want it (Enter drops it), Space (Yellow) ticks,
//              Delete (Red) removes the ticked ones, M (Green) moves them to
//              another list, Left goes back, Esc closes.
Rectangle {
    id: fv
    anchors.fill: parent
    visible: false
    color: fv.th.bg

    property int fs: 20
    property real cr: 1
    property real pad: 1
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b", faint: "#686873",
                       line: "#34343c", surface: "#26262b", field: "#1b1b1f",
                       accent: "#58a6ff", warn: "#ff8a80"})

    property var lists: []
    property var items: []
    property int col: 0                 // 0 lists, 1 channels
    property int li: 0
    property int ci: 0
    property bool grab: false           // a channel is picked up
    property var ticks: ({})
    property int tickCount: 0
    property string overlay: ""         // "", "move", "delete", "rename"
    property int target: 0              // the list chosen in "move"
    property bool keep: true            // "delete": Keep is the chosen answer
    property string note: ""

    signal closed()

    readonly property string listId: li < lists.length ? lists[li].id : ""
    readonly property bool isMain: li < lists.length && lists[li].main

    function reload() {
        lists = backend.favLists()
        li = Math.max(0, Math.min(li, lists.length - 1))
        items = listId === "" ? [] : backend.favItems(listId)
        ci = Math.max(0, Math.min(ci, items.length - 1))
    }
    function open() {
        li = 0; ci = 0; col = 0; grab = false; overlay = ""; note = ""
        clearTicks()
        reload()
        visible = true
        forceActiveFocus()
    }
    function close() {
        visible = false
        backend.favDone()
        closed()
    }
    function clearTicks() { ticks = ({}); tickCount = 0 }
    function tick(i) {
        if (i < 0 || i >= items.length) return
        var t = Object.assign({}, ticks), id = items[i].id
        if (t[id]) delete t[id]; else t[id] = true
        ticks = t
        tickCount = Object.keys(t).length
    }
    // what Remove / Move act on: the ticked channels, or the one under the cursor
    function chosen() {
        var out = []
        if (tickCount > 0) {
            for (var i = 0; i < items.length; ++i) if (ticks[items[i].id]) out.push(items[i].id)
        } else if (ci < items.length) out.push(items[ci].id)
        return out
    }
    function removeChosen() {
        var ids = chosen()
        if (ids.length === 0) return
        var n = backend.favRemove(listId, ids)
        note = n + (n === 1 ? " channel removed" : " channels removed")
        clearTicks(); reload()
    }
    function openMove() {
        if (chosen().length === 0 || lists.length < 2) { note = "There is no other list to move to"; return }
        target = li === 0 ? 1 : 0
        overlay = "move"
    }
    function stepTarget(d) {            // the next list that is not the one we are in
        var n = lists.length, t = target
        do { t = (t + d + n) % n } while (t === li)
        target = t
    }
    function doMove() {
        var ids = chosen()
        var n = backend.favMoveTo(ids, listId, lists[target].id)
        note = n + (n === 1 ? " channel" : " channels") + " moved to " + lists[target].name
        overlay = ""
        clearTicks(); reload()
    }
    function newList() {
        var name = backend.favNew("")
        if (name === "") return
        reload()
        for (var i = 0; i < lists.length; ++i) if (lists[i].id === name) li = i
        col = 0
        note = "New list: " + name + ". Press R to rename it"
        reload()
    }
    function startRename() {
        if (isMain) { note = "The main list keeps its name"; return }
        nameField.text = lists[li].id
        overlay = "rename"
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    function finishRename(save) {
        var old = lists[li].id, name = nameField.text
        overlay = ""
        fv.forceActiveFocus()
        if (save && name.trim() !== "" && name !== old) {
            if (backend.favRename(old, name)) {
                note = "Renamed to " + name
                reload()
                for (var i = 0; i < lists.length; ++i) if (lists[i].id === name.trim().replace(/\s+/g, " ")) li = i
            } else note = "That name is taken"
        }
    }
    function shift(d) {
        if (ci >= items.length) return
        var at = backend.favShift(listId, items[ci].id, d)
        if (at >= 0) { reload(); ci = at }
    }

    Keys.onPressed: (e) => {
        var k = e.key
        var ok = k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select
        var back = k === Qt.Key_Escape || k === Qt.Key_Back
        e.accepted = true
        note = ""
        if (overlay === "move") {
            if (k === Qt.Key_Up) stepTarget(-1)
            else if (k === Qt.Key_Down) stepTarget(1)
            else if (ok) doMove()
            else if (back) overlay = ""
            return
        }
        if (overlay === "delete") {
            if (k === Qt.Key_Left || k === Qt.Key_Right) keep = !keep
            else if (ok) {
                if (!keep) { backend.favDelete(listId); li = 0; reload(); note = "List deleted: its channels are in Main" }
                overlay = ""
            }
            else if (back) overlay = ""
            return
        }
        if (col === 0) {
            if (k === Qt.Key_Up) { li = Math.max(0, li - 1); ci = 0; clearTicks(); reload() }
            else if (k === Qt.Key_Down) { li = Math.min(lists.length - 1, li + 1); ci = 0; clearTicks(); reload() }
            else if ((k === Qt.Key_Right || ok) && items.length > 0) col = 1
            else if (k === Qt.Key_N || k === Qt.Key_Blue) newList()
            else if (k === Qt.Key_R || k === Qt.Key_F2) startRename()
            else if (k === Qt.Key_Delete || k === Qt.Key_Backspace) {
                if (isMain) note = "The main list cannot be deleted"
                else { keep = true; overlay = "delete" }
            }
            else if (back) close()
            return
        }
        // channels
        if (k === Qt.Key_Up) { if (grab) shift(-1); else ci = Math.max(0, ci - 1) }
        else if (k === Qt.Key_Down) { if (grab) shift(1); else ci = Math.min(items.length - 1, ci + 1) }
        else if (k === Qt.Key_Left && !grab) col = 0
        else if (ok) grab = !grab && items.length > 0
        else if (k === Qt.Key_Space || k === Qt.Key_Yellow) { tick(ci); if (ci < items.length - 1) ci++ }
        else if (k === Qt.Key_Delete || k === Qt.Key_Backspace || k === Qt.Key_Red) removeChosen()
        else if (k === Qt.Key_M || k === Qt.Key_Green) openMove()
        else if (back) { if (grab) grab = false; else if (tickCount > 0) clearTicks(); else col = 0 }
        if (items.length === 0) { col = 0; grab = false }
    }

    MouseArea { anchors.fill: parent }

    Text {
        x: fv.fs * 3; y: fv.fs * 1.4
        text: "Manage favourites"
        font.pixelSize: fv.fs * 1.9
        font.bold: true
        color: fv.th.text
    }
    Text {
        x: fv.fs * 3; y: fv.fs * 4
        width: fv.width - fv.fs * 6
        elide: Text.ElideRight
        text: fv.note !== "" ? fv.note
              : "These are the favourites of the desktop dopeIPTV app too."
        font.pixelSize: fv.fs * 0.9
        color: fv.note !== "" ? fv.th.accent : fv.th.muted
    }

    // ---- the lists --------------------------------------------------------
    ListView {
        id: listView
        x: fv.fs * 3; y: fv.fs * 6
        width: fv.width * 0.3
        height: fv.height - y - fv.fs * 5
        clip: true
        interactive: false
        spacing: fv.fs * 0.3 * fv.pad
        model: fv.lists
        currentIndex: fv.li
        highlightMoveDuration: 0
        delegate: Rectangle {
            readonly property bool here: index === fv.li
            width: listView.width
            height: fv.fs * (1.8 + 2.4 * fv.pad)
            radius: fv.cr * fv.fs * 0.5
            color: here ? (fv.col === 0 ? fv.th.accent : fv.th.line) : fv.th.surface
            Text {
                anchors.verticalCenter: parent.verticalCenter
                x: fv.fs
                width: parent.width - fv.fs * 4.5
                elide: Text.ElideRight
                text: modelData.name
                font.pixelSize: fv.fs * 1.2
                font.bold: true
                color: parent.here && fv.col === 0 ? fv.th.bg : fv.th.text
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: fv.fs
                text: modelData.count
                font.pixelSize: fv.fs
                color: parent.here && fv.col === 0 ? fv.th.bg : fv.th.muted
            }
            MouseArea {
                anchors.fill: parent
                onClicked: { fv.li = index; fv.ci = 0; fv.clearTicks(); fv.reload(); fv.col = 0 }
            }
        }
    }

    // ---- the channels -----------------------------------------------------
    ListView {
        id: chanView
        x: fv.fs * 3 + fv.width * 0.3 + fv.fs * 1.5
        y: fv.fs * 6
        width: fv.width - x - fv.fs * 3
        height: fv.height - y - fv.fs * 5
        clip: true
        interactive: false
        spacing: fv.fs * 0.3 * fv.pad
        model: fv.items
        currentIndex: fv.ci
        highlightMoveDuration: 0
        delegate: Rectangle {
            readonly property bool here: index === fv.ci && fv.col === 1
            readonly property bool ticked: fv.ticks[modelData.id] === true
            width: chanView.width
            height: fv.fs * (1.8 + 2.4 * fv.pad)
            radius: fv.cr * fv.fs * 0.5
            color: here ? (fv.grab ? fv.th.warn : fv.th.accent) : fv.th.surface
            Rectangle {                     // the tick box
                x: fv.fs * 0.9
                anchors.verticalCenter: parent.verticalCenter
                width: fv.fs * 1.3; height: width
                radius: width * 0.25
                color: parent.ticked ? (parent.here ? fv.th.bg : fv.th.accent) : "transparent"
                border.width: 2
                border.color: parent.here ? fv.th.bg : fv.th.faint
                Text {
                    anchors.centerIn: parent
                    visible: parent.parent.ticked
                    text: "✓"
                    font.pixelSize: fv.fs
                    font.bold: true
                    color: parent.parent.here ? (fv.grab ? fv.th.warn : fv.th.accent) : fv.th.bg
                }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                x: fv.fs * 3
                width: parent.width - x - fv.fs * 8
                elide: Text.ElideRight
                text: modelData.name
                font.pixelSize: fv.fs * 1.2
                color: parent.here ? fv.th.bg : fv.th.text
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: fv.fs
                visible: parent.here && fv.grab
                text: "↕  moving"
                font.pixelSize: fv.fs * 0.9
                font.bold: true
                color: fv.th.bg
            }
            MouseArea {
                anchors.fill: parent
                onClicked: { fv.col = 1; fv.ci = index }
            }
        }
        Text {
            visible: fv.items.length === 0
            x: fv.fs; y: fv.fs
            text: "No channels in this list yet.\nPress F on a channel to add one."
            font.pixelSize: fv.fs
            color: fv.th.muted
        }
    }

    // ---- what the keys do -------------------------------------------------
    Text {
        anchors.left: parent.left
        anchors.leftMargin: fv.fs * 3
        anchors.right: parent.right
        anchors.rightMargin: fv.fs * 3
        anchors.bottom: parent.bottom
        anchors.bottomMargin: fv.fs * 1.4
        wrapMode: Text.Wrap
        font.pixelSize: fv.fs * 0.85
        color: fv.th.faint
        text: fv.col === 0
              ? "Up / Down: lists    Right: open    N: new list    R: rename    Delete: delete list    Esc: done"
              : (fv.grab ? "Up / Down: move the channel    Enter: drop it    Esc: drop it"
                         : "Enter: pick up and move    Space: tick    Delete: remove"
                           + (fv.tickCount > 0 ? " " + fv.tickCount + " ticked" : "")
                           + "    M: move to another list    Left: lists")
    }

    // ---- move to another list ---------------------------------------------
    Rectangle {
        visible: fv.overlay === "move"
        anchors.fill: parent
        color: "#cc000000"
        z: 5
        MouseArea { anchors.fill: parent }
        Rectangle {
            anchors.centerIn: parent
            width: fv.fs * 24
            height: fv.fs * (5 + fv.lists.length * 2.6)
            radius: fv.cr * fv.fs
            color: fv.th.surface
            Text {
                x: fv.fs * 1.5; y: fv.fs * 1.2
                text: "Move " + fv.chosen().length + (fv.chosen().length === 1 ? " channel to" : " channels to")
                font.pixelSize: fv.fs * 1.3
                font.bold: true
                color: fv.th.text
            }
            Column {
                x: fv.fs * 1.2; y: fv.fs * 3.6
                width: parent.width - fv.fs * 2.4
                spacing: fv.fs * 0.3
                Repeater {
                    model: fv.lists
                    Rectangle {
                        visible: index !== fv.li
                        width: parent.width
                        height: visible ? fv.fs * 2.3 : 0
                        radius: fv.cr * fv.fs * 0.4
                        color: index === fv.target ? fv.th.accent : "transparent"
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            x: fv.fs
                            text: modelData.name
                            font.pixelSize: fv.fs * 1.1
                            color: index === fv.target ? fv.th.bg : fv.th.text
                        }
                    }
                }
            }
        }
    }

    // ---- delete a list ----------------------------------------------------
    Rectangle {
        visible: fv.overlay === "delete"
        anchors.fill: parent
        color: "#cc000000"
        z: 5
        MouseArea { anchors.fill: parent }
        Rectangle {
            anchors.centerIn: parent
            width: fv.fs * 28
            height: fv.fs * 10
            radius: fv.cr * fv.fs
            color: fv.th.surface
            Text {
                x: fv.fs * 1.5; y: fv.fs * 1.3
                width: parent.width - fv.fs * 3
                wrapMode: Text.Wrap
                text: "Delete the list “" + (fv.li < fv.lists.length ? fv.lists[fv.li].name : "") +
                      "”? Its channels move to Main."
                font.pixelSize: fv.fs * 1.15
                color: fv.th.text
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: fv.fs * 1.3
                spacing: fv.fs
                Repeater {
                    model: ["Keep it", "Delete"]
                    Rectangle {
                        width: fv.fs * 7; height: fv.fs * 2.4
                        radius: height / 2
                        color: (index === 0) === fv.keep ? fv.th.accent : "transparent"
                        border.width: 2
                        border.color: fv.th.accent
                        Text {
                            anchors.centerIn: parent
                            text: modelData
                            font.pixelSize: fv.fs
                            font.bold: true
                            color: (index === 0) === fv.keep ? fv.th.bg : fv.th.text
                        }
                    }
                }
            }
        }
    }

    // ---- rename a list ----------------------------------------------------
    Rectangle {
        visible: fv.overlay === "rename"
        anchors.fill: parent
        color: "#cc000000"
        z: 5
        MouseArea { anchors.fill: parent }
        Rectangle {
            anchors.centerIn: parent
            width: fv.fs * 28
            height: fv.fs * 8
            radius: fv.cr * fv.fs
            color: fv.th.surface
            Text {
                x: fv.fs * 1.5; y: fv.fs * 1.2
                text: "Name this list"
                font.pixelSize: fv.fs * 1.3
                font.bold: true
                color: fv.th.text
            }
            Rectangle {
                x: fv.fs * 1.5; y: fv.fs * 3.6
                width: parent.width - fv.fs * 3
                height: fv.fs * 2.6
                radius: fv.cr * fv.fs * 0.4
                color: fv.th.field
                border.width: 2
                border.color: fv.th.accent
                TextInput {
                    id: nameField
                    anchors.fill: parent
                    anchors.margins: fv.fs * 0.5
                    verticalAlignment: TextInput.AlignVCenter
                    font.pixelSize: fv.fs * 1.2
                    color: fv.th.text
                    selectionColor: fv.th.accent
                    maximumLength: 40
                    clip: true
                    Keys.onReturnPressed: fv.finishRename(true)
                    Keys.onEnterPressed: fv.finishRename(true)
                    Keys.onEscapePressed: fv.finishRename(false)
                    Keys.onBackPressed: fv.finishRename(false)
                }
            }
            Text {
                x: fv.fs * 1.5
                anchors.bottom: parent.bottom
                anchors.bottomMargin: fv.fs * 0.8
                text: "Enter: save    Esc: cancel"
                font.pixelSize: fv.fs * 0.8
                color: fv.th.faint
            }
        }
    }
}
