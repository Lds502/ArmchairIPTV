import QtQuick

// Add a playlist, one question to a screen (the same steps as the Android app): the type, the address, the login
// that type needs, a name, a guide link, the refresh. Enter goes on, Esc goes back, Up / Down move between the box and the
// Back / Next buttons under it (Left / Right pick one), Left / Right change the refresh. Shown when no playlist is saved yet, or from Settings > Playlists.
Rectangle {
    id: form
    anchors.fill: parent
    visible: false
    color: form.th.bg

    property int fs: 20
    property real cr: 1                 // corner roundness (Settings > Appearance)
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b", faint: "#686873",
                       line: "#34343c", surface: "#26262b", field: "#1b1b1f",
                       accent: "#58a6ff", warn: "#ff8a80"})
    property var kinds: [{key: "xtream", label: "Xtream Codes (server + login)"},
                         {key: "m3u", label: "M3U playlist (URL)"}]
    property var refreshes: [{key: "never", label: "Never"}]
    property bool forced: false     // nothing saved: asked again at every start
    property bool busy: false
    property string message: ""
    property int kindIdx: 0
    property int refIdx: 0
    property int si: 0              // which step the remote is on
    property string editId: ""      // editing this saved playlist ("" = adding)
    property bool onButtons: false  // the keys are on the Back / Next row under the box, not in the box or the list
    property int btn: 1             // which of them: 0 Back (Cancel on the first step), 1 Next

    // what has been typed so far
    property string vName: ""
    property string vServer: ""
    property string vUser: ""       // the username, or the MAC address for a portal
    property string vPass: ""
    property string vEpg: ""

    readonly property string kindKey: kinds.length ? kinds[Math.min(kindIdx, kinds.length - 1)].key : "xtream"
    readonly property string kindName: kinds.length ? kinds[Math.min(kindIdx, kinds.length - 1)].label.split(" (")[0] : ""
    // The steps this type has, in order.
    readonly property var steps: {
        var r = ["kind", "server"]
        if (kindKey === "xtream") r.push("user", "pass")
        else if (kindKey === "stalker") r.push("user")
        r.push("name", "guide", "refresh")
        return r
    }
    readonly property string step: steps[Math.min(si, steps.length - 1)]
    readonly property bool typing: step !== "kind" && step !== "refresh"

    readonly property string title: {
        if (step === "kind") return editId !== "" ? "Edit playlist" : (forced ? "Add your playlist" : "Add a playlist")
        if (step === "server") return kindKey === "m3u" ? "Playlist address" : kindKey === "stalker" ? "Portal address" : "Server address or link"
        if (step === "user") return kindKey === "stalker" ? "MAC address" : "Username"
        if (step === "pass") return "Password"
        if (step === "name") return "Name (optional)"
        if (step === "guide") return "Custom TV guide links (optional)"
        return "Auto-refresh"
    }
    readonly property string help: {
        if (step === "kind") return "What kind of playlist is it? Most providers give you Xtream Codes or an M3U link."
        if (step === "server") return kindKey === "m3u" ? "The address of an .m3u playlist, or a file on this computer."
                                  : kindKey === "stalker" ? "The portal address, often ending in /c/."
                                  : "Your provider's server with its port, or paste the whole link your provider gave you."
        if (step === "user") return kindKey === "stalker" ? "The MAC address your provider registered."
                                  : "Not needed when the link already has it. Press Enter to skip."
        if (step === "pass") return "Not needed when the link already has it."
        if (step === "name") return "How this playlist is shown in the app. Press Enter to use the provider's address."
        if (step === "guide") return "Only if you have your own XMLTV guide links. For more than one, put a space between them. Press Enter to use the provider's."
        return "How often the channel list is fetched again. Left and Right change it."
    }
    readonly property string hint: {
        if (step === "server") return kindKey === "m3u" ? "https://example.com/playlist.m3u"
                                    : kindKey === "stalker" ? "http://portal.example.com/c/" : "http://example.com:8080"
        if (step === "user") return kindKey === "stalker" ? "00:1A:79:12:34:56" : ""
        if (step === "name") return "e.g. My provider"
        return ""
    }

    signal submitted(string kind, string server, string user, string password,
                     string name, string mac, string epg, string refresh)
    signal edited(string pid, string kind, string server, string user,
                  string password, string name, string mac, string epg,
                  string refresh)
    signal closed()

    readonly property bool hasBack: si > 0 || !forced
    readonly property bool hasNext: step !== "kind"
    function enterButtons() {
        if (busy || (!hasBack && !hasNext)) return
        onButtons = true
        btn = hasNext ? 1 : 0
        form.forceActiveFocus()
    }
    function leaveButtons() { onButtons = false; showStep() }
    function pressButton() { if (btn === 0) back(); else next() }
    onStepChanged: { onButtons = false; Qt.callLater(showStep) }

    function valueOf(s) {
        return s === "server" ? vServer : s === "user" ? vUser : s === "pass" ? vPass : s === "name" ? vName : vEpg
    }
    function store(s, v) {
        if (s === "server") vServer = v
        else if (s === "user") vUser = v
        else if (s === "pass") vPass = v
        else if (s === "name") vName = v
        else vEpg = v
    }
    function showStep() {
        if (!visible) return
        if (typing) {
            ti.text = valueOf(step)
            ti.forceActiveFocus()
            ti.cursorPosition = ti.text.length
        } else {
            form.forceActiveFocus()
        }
    }

    // Fill the form from a saved playlist (Settings > Playlists > Edit).
    function openEdit(p) {
        open(false, "")
        editId = p.id
        var ki = -1, ri = -1
        for (var i = 0; i < kinds.length; ++i) if (kinds[i].key === p.kind) ki = i
        for (var j = 0; j < refreshes.length; ++j) if (refreshes[j].key === p.refresh) ri = j
        kindIdx = ki >= 0 ? ki : 0
        refIdx = ri >= 0 ? ri : 0
        vName = p.name; vServer = p.server
        vUser = p.kind === "stalker" ? p.mac : p.username
        vPass = p.password; vEpg = p.epg_url
        si = 1                      // editing starts at the address; Back reaches the type
        Qt.callLater(showStep)
    }

    function open(isForced, msg) {
        editId = ""
        forced = isForced
        message = msg
        busy = false
        kindIdx = 0
        refIdx = 0
        vName = ""; vServer = ""; vUser = ""; vPass = ""; vEpg = ""
        si = 0
        visible = true
        Qt.callLater(showStep)
    }
    function close() {
        visible = false
        vPass = ""
        ti.text = ""
        busy = false
        closed()
    }
    function fail(msg) {
        busy = false
        message = msg
    }
    function submit() {
        busy = true
        message = "Checking the login..."
        var ref = refreshes.length ? refreshes[Math.min(refIdx, refreshes.length - 1)].key : "never"
        var stalker = kindKey === "stalker"
        var login = kindKey === "xtream"
        var user = login ? vUser : ""
        var pass = login ? vPass : ""
        var mac = stalker ? vUser : ""
        if (editId !== "")
            edited(editId, kindKey, vServer, user, pass, vName, mac, vEpg, ref)
        else
            submitted(kindKey, vServer, user, pass, vName, mac, vEpg, ref)
    }
    function next() {
        if (busy) return
        if (step === "server" && vServer.trim() === "") { message = "Enter the address first."; return }
        message = ""
        if (step === "refresh") submit()
        else si = si + 1
    }
    function back() {
        if (busy) return
        message = ""
        if (si > 0) si = si - 1
        else if (!forced) close()           // with no playlist the app just waits
    }
    function cycleRefresh(d) {
        if (busy || refreshes.length === 0) return
        refIdx = (refIdx + d + refreshes.length) % refreshes.length
    }
    function pickKind(i) {
        if (busy) return
        kindIdx = Math.max(0, Math.min(kinds.length - 1, i))
        message = ""
    }

    // Up and Down move between the box (or the list) and the Back / Next row; they never change the step. Enter goes on, Esc goes back.
    Keys.onPressed: (e) => {
        if (onButtons) {
            if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Select) { if (!e.isAutoRepeat) pressButton() }
            else if (e.key === Qt.Key_Left && hasBack && hasNext) btn = 0
            else if (e.key === Qt.Key_Right && hasBack && hasNext) btn = 1
            else if (e.key === Qt.Key_Up || e.key === Qt.Key_Backtab) leaveButtons()
            else if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back) back()
        } else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter || e.key === Qt.Key_Select) {
            if (!e.isAutoRepeat) next()
        } else if (e.key === Qt.Key_Up || e.key === Qt.Key_Backtab) {
            if (step === "kind") pickKind(kindIdx - 1)
        } else if (e.key === Qt.Key_Down || e.key === Qt.Key_Tab) {
            if (step === "kind" && kindIdx < kinds.length - 1) pickKind(kindIdx + 1)
            else enterButtons()
        } else if (e.key === Qt.Key_Left && step === "refresh") {
            cycleRefresh(-1)
        } else if (e.key === Qt.Key_Right && step === "refresh") {
            cycleRefresh(1)
        } else if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back) {
            back()
        }
        e.accepted = true           // nothing leaks to the screen behind
    }

    MouseArea { anchors.fill: parent }

    Column {
        id: col
        anchors.horizontalCenter: parent.horizontalCenter
        y: form.fs * 2.2
        width: Math.min(form.fs * 40, form.width * 0.88)
        spacing: form.fs * 0.3

        Text {
            width: parent.width
            text: form.step === "kind" ? "" : "Step " + (form.si + 1) + " of " + form.steps.length + "   •   " + form.kindName
            font.pixelSize: form.fs * 0.8
            color: form.th.faint
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            text: form.title
            font.pixelSize: form.fs * 1.9
            font.bold: true
            color: form.th.text
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: form.help
            font.pixelSize: form.fs * 0.9
            color: form.th.muted
        }
        Item { width: 1; height: form.fs * 0.4 }

        // the type: one row each
        Repeater {
            model: form.step === "kind" ? form.kinds : []
            delegate: Rectangle {
                required property var modelData
                required property int index
                readonly property bool here: index === form.kindIdx
                width: col.width
                height: form.fs * 2.6
                radius: form.cr * form.fs * 0.3
                color: here ? form.th.accent : form.th.field
                border.width: here ? 3 : 1
                border.color: here ? form.th.accent : form.th.line
                Text {
                    anchors.fill: parent
                    anchors.leftMargin: form.fs * 0.8
                    anchors.rightMargin: form.fs * 0.8
                    verticalAlignment: Text.AlignVCenter
                    text: modelData.label
                    elide: Text.ElideRight
                    font.pixelSize: form.fs * 1.1
                    font.bold: here
                    color: here ? form.th.bg : form.th.text
                }
                MouseArea { anchors.fill: parent; onClicked: { form.pickKind(index); form.next() } }
            }
        }

        // the one text box of a typing step
        Rectangle {
            visible: form.typing
            width: parent.width
            height: form.fs * 3.2
            radius: form.cr * form.fs * 0.3
            color: form.th.field
            border.width: 3
            border.color: form.th.accent
            TextInput {
                id: ti
                anchors.fill: parent
                anchors.margins: form.fs * 0.8
                verticalAlignment: TextInput.AlignVCenter
                font.pixelSize: form.fs * 1.3
                color: form.th.text
                clip: true
                selectByMouse: true
                echoMode: form.step === "pass" ? TextInput.Password : TextInput.Normal
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                onTextEdited: form.store(form.step, text)
                Keys.onPressed: (e) => {
                    if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) {
                        form.next()
                        e.accepted = true
                    } else if (e.key === Qt.Key_Down || e.key === Qt.Key_Tab) {
                        form.enterButtons()                 // down to Back / Next
                        e.accepted = true
                    } else if (e.key === Qt.Key_Up || e.key === Qt.Key_Backtab) {
                        e.accepted = true                   // nothing above the box
                    } else if (e.key === Qt.Key_Escape) {
                        form.back()
                        e.accepted = true
                    }
                }
            }
            Text {
                anchors.fill: ti
                verticalAlignment: Text.AlignVCenter
                visible: ti.text === ""
                text: form.hint
                elide: Text.ElideRight
                font.pixelSize: form.fs * 1.2
                color: form.th.faint
            }
        }

        // the refresh, and the button that finishes
        Rectangle {
            visible: form.step === "refresh"
            width: parent.width
            height: form.fs * 2.6
            radius: form.cr * form.fs * 0.3
            color: form.th.field
            border.width: 3
            border.color: form.th.accent
            Text {
                anchors.left: parent.left
                anchors.leftMargin: form.fs * 0.7
                anchors.verticalCenter: parent.verticalCenter
                text: "‹"
                font.pixelSize: form.fs * 1.4
                color: form.th.accent
            }
            Text {
                anchors.centerIn: parent
                text: form.refreshes.length ? form.refreshes[Math.min(form.refIdx, form.refreshes.length - 1)].label : ""
                font.pixelSize: form.fs * 1.1
                color: form.th.text
            }
            Text {
                anchors.right: parent.right
                anchors.rightMargin: form.fs * 0.7
                anchors.verticalCenter: parent.verticalCenter
                text: "›"
                font.pixelSize: form.fs * 1.4
                color: form.th.accent
            }
            MouseArea { anchors.fill: parent; onClicked: (m) => form.cycleRefresh(m.x > width / 2 ? 1 : -1) }
        }
        Item { width: 1; height: form.fs * 0.4 }
        // the buttons of every step: Back (or Cancel on the first step of a form that can be left) and Next, which becomes the one that saves on the last step
        Row {
            visible: form.hasBack || form.hasNext
            width: parent.width
            spacing: form.fs * 0.6
            Rectangle {
                visible: form.hasBack
                readonly property bool here: form.onButtons && form.btn === 0
                width: form.hasBack ? parent.width * 0.3 : 0
                height: form.fs * 3
                radius: form.cr * form.fs * 0.4
                color: here ? form.th.accent : form.th.field
                border.width: here ? 0 : 1
                border.color: form.th.line
                Text {
                    anchors.centerIn: parent
                    text: form.si > 0 ? "Back" : "Cancel"
                    font.pixelSize: form.fs * 1.1
                    font.bold: parent.here
                    color: parent.here ? form.th.bg : form.th.text
                }
                Rectangle {                      // a ring just outside the button that has the keys, in the theme's colour
                    visible: form.onButtons && form.btn === 0
                    anchors.fill: parent
                    anchors.margins: -form.fs * 0.28
                    radius: parent.radius + form.fs * 0.28
                    color: "transparent"
                    border.width: 2
                    border.color: form.th.accent
                }
                MouseArea { anchors.fill: parent; onClicked: form.back() }
            }
            Rectangle {
                visible: form.hasNext
                // pink while it is the button Enter would press: when the keys are in the box, or on this button; dark while Back has them
                readonly property bool here: !(form.onButtons && form.btn === 0)
                width: !form.hasNext ? 0 : (form.hasBack ? parent.width - parent.width * 0.3 - parent.spacing : parent.width)
                height: form.fs * 3
                radius: form.cr * form.fs * 0.4
                color: here ? form.th.accent : form.th.field
                border.width: here ? 0 : 1
                border.color: form.th.line
                Text {
                    anchors.centerIn: parent
                    text: form.step === "refresh" ? (form.busy ? "Checking..." : (form.editId !== "" ? "Check and save" : "Sign in and save")) : "Next"
                    font.pixelSize: form.fs * 1.15
                    font.bold: parent.here
                    color: parent.here ? form.th.bg : form.th.text
                }
                Rectangle {                      // a ring just outside the button that has the keys, in the theme's colour
                    visible: form.onButtons && form.btn === 1
                    anchors.fill: parent
                    anchors.margins: -form.fs * 0.28
                    radius: parent.radius + form.fs * 0.28
                    color: "transparent"
                    border.width: 2
                    border.color: form.th.accent
                }
                MouseArea { anchors.fill: parent; onClicked: form.next() }
            }
        }

        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: form.message
            visible: text !== ""
            font.pixelSize: form.fs
            color: form.busy ? form.th.muted : form.th.warn
        }
    }
}
