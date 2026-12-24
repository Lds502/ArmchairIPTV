import QtQuick

// Settings: a list of pages, each a list of rows.
//   Up / Down choose    Left / Right change    Enter does it / opens
//   Esc goes back (from a page to the list, from the list closes)
// What each row is, and what it does, comes from the backend (prefs.py).
Rectangle {
    id: ss
    anchors.fill: parent
    visible: false
    color: ss.th.bg

    property int fs: 20
    property real cr: 1                 // corner roundness (Settings > Appearance)
    property real pad: 1                // below 1 trims row padding (small menus)
    property var th: ({bg: "#121214", text: "#ececf0", muted: "#8f8f9b", faint: "#686873",
                       line: "#34343c", surface: "#26262b", field: "#1b1b1f",
                       accent: "#58a6ff", warn: "#ff8a80"})
    property string page: ""            // "" = the list of pages
    property int cur: 0
    property var curRows: ss.page === "" ? ss.listRows : ss.pageRows
    readonly property var pages: {
        return backend.settingSections.slice()
    }
    // The list of pages is just the pages. "Reset all settings" and "Reset everything" are rows of Settings > System.
    readonly property var listRows: ss.pages
    readonly property var pageRows: ss.rows
    property bool armed: false          // (no row asks twice here any more: the resets ask in the backend)
    onCurChanged: armed = false
    onPageChanged: armed = false
    // Read settingsRev so the rows are asked for again whenever one changes.
    readonly property var rows: {
        var rev = backend.settingsRev
        return ss.page === "" ? [] : backend.settingRows(ss.page)
    }
    readonly property var pageInfo: {
        var all = backend.settingSections.concat(backend.settingSubsections)
        for (var i = 0; i < all.length; ++i)
            if (all[i].id === ss.page) return all[i]
        return ({label: "Settings", help: ""})
    }

    // Rows are the same size on every page; a long page scrolls rather than shrinking them.
    function rowUnits(r) {
        // every row the same height; one line when the card carries the help
        if (r.kind === "header") return 1.9                  // a heading over the rows below
        return ss.showCard ? 1.2 + 2.0 * ss.pad : 1.8 + 2.4 * ss.pad
    }
    readonly property real availH: ss.height - ss.fs * 9
    readonly property real fit: 1
    // The height of every row and gap together, worked out from the rows (not read back from the list, which only
    // knows the rows it has drawn so far), and where a row starts: what scrolling a long page needs.
    function rowTop(i) {
        var t = 0
        for (var j = 0; j < i && j < ss.curRows.length; ++j)
            t += ss.fs * ss.rowUnits(ss.curRows[j]) * ss.fit + ss.fs * 0.3 * ss.pad * ss.fit
        return t
    }
    readonly property real listH: ss.rowTop(ss.curRows.length) - (ss.curRows.length > 0 ? ss.fs * 0.3 * ss.pad * ss.fit : 0)

    readonly property real gap: fs * 1.2
    readonly property real cardW: fs * 18
    // The card is for a page's rows (the list of pages explains itself),
    // and only when the screen is wide enough for both.
    readonly property bool showCard: width * 0.94 - gap - cardW >= fs * 24
    // Room for the card is kept on every page, so the title, the rows and
    // the card sit in the same place wherever you are in Settings.
    readonly property bool wide: width * 0.94 - gap - cardW >= fs * 24

    signal playlistsRequested()
    signal favouritesRequested()

    onRowsChanged: Qt.callLater(function() {
        if (ss.page !== "") {
            ss.cur = Math.max(0, Math.min(ss.cur, ss.curRows.length - 1))
            if (!ss.selectable(ss.cur)) ss.cur = ss.firstRow()
            lv.currentIndex = ss.cur
        }
    })

    // Headings are not chosen: the cursor moves over them.
    function selectable(i) { var r = ss.curRows[i]; return !!r && r.kind !== "header" }
    function firstRow() { for (var i = 0; i < ss.curRows.length; ++i) if (selectable(i)) return i; return 0 }
    function move(d) {
        var n = ss.curRows.length, i = ss.cur
        while (true) {
            i += d
            if (i < 0 || i >= n) return                 // stay where it is at either end
            if (selectable(i)) { ss.cur = i; return }
        }
    }
    function open() { page = ""; cur = 0; visible = true; forceActiveFocus() }
    function close() { visible = false; nav.forceActiveFocus() }
    function back() {
        if (page === "") close()
        else if (pageInfo.parent) {                    // a page opened from another: back to its row
            var was = page
            page = pageInfo.parent
            var rs = backend.settingRows(page)
            cur = firstRow()
            for (var j = 0; j < rs.length; ++j)
                if (rs[j].id === was || (was === "custom" && rs[j].id === "customtheme")) cur = j
        }
        else { var was = page; page = ""; cur = 0
               for (var i = 0; i < pages.length; ++i) if (pages[i].id === was) cur = i }
    }
    function enterPage(id) {
        page = id
        cur = firstRow()
        if (id === "playlists") backend.activateSetting("account")      // fresh answer on arrival
    }
    function activate() {
        var r = curRows[cur]
        if (!r) return
        if (r.kind === "fixed") return                  // the version: nothing to change
        if (page === "") { enterPage(r.id); return }
        if (r.id === "playlistscreen") { playlistsRequested(); return }
        if (r.id === "favscreen") { favouritesRequested(); return }
        if (r.id === "customtheme") { page = "custom"; cur = firstRow(); return }
        if (r.kind === "page") { page = r.id; cur = firstRow(); return }
        if (r.colour) { openHex(r); return }
        if (r.id === "recdir") { openBrowse(r); return }       // a folder browser, with / to type a path instead
        if (r.kind === "text") { openText(r); return }
        backend.activateSetting(r.id)
    }
    // Enter on "Choose another folder": walk the folders (drives are listed first) and pick one.
    property string browsePath: ""
    property var browseItems: []
    property var browseRow: null
    function openBrowse(r) {
        browseRow = r
        browseGo("")
        browseBox.visible = true
        browseBox.forceActiveFocus()
    }
    function browseGo(path) {
        browsePath = path
        browseItems = backend.browseFolders(path)
        browseList.currentIndex = browseItems.length > 0 ? (path === "" ? 0 : 0) : -1
        browseList.positionViewAtBeginning()
    }
    function browseEnter() {
        var it = browseItems[browseList.currentIndex]
        if (!it) return
        if (it.kind === "use" || it.kind === "new") { backend.chooseRecFolder(it.path); closeBrowse() }
        else browseGo(it.path)                              // a place, a folder, or up
    }
    function browseUp() { if (browsePath !== "") browseGo(browseItems.length > 2 && browseItems[2].kind === "up" ? browseItems[2].path : "") }
    function closeBrowse() {
        browseBox.visible = false
        ss.forceActiveFocus()
    }
    // Enter on a text setting: a box to type it in (Enter saves, Esc cancels).
    property string textFor: ""
    function openText(r) {
        textFor = r.id
        textTitle.text = r.label
        textInput.text = r.value === "None" ? "" : r.value
        var h = backend.textHint(r.id)
        textExample.text = h[0]
        textHelp.text = h[1]
        textBox.visible = true
        textInput.forceActiveFocus()
        textInput.selectAll()
    }
    function closeText(apply) {
        if (apply) backend.setText(textFor, textInput.text)
        textBox.visible = false
        textFor = ""
        ss.forceActiveFocus()
    }
    // Enter on a Custom colour: a picker (shades and hues) with a hex box.
    property string hexFor: ""
    readonly property int pCols: 24
    readonly property int pRows: 9
    property int pc: 0
    property int pr: 0
    function cellColour(c, r) {
        if (r === 8) return Qt.hsla(0, 0, c / (pCols - 1), 1)                 // greys
        if (r === 7) return Qt.hsla(c / pCols, 0.35, 0.3, 1)                  // muted
        return Qt.hsla(c / pCols, 0.85, [0.12, 0.22, 0.34, 0.46, 0.58, 0.7, 0.84][r], 1)
    }
    function openHex(r) {
        hexFor = r.id
        hexTitle.text = r.label
        hexInput.text = r.hex
        // start on the nearest swatch to the colour now
        var want = r.hex !== "" ? Qt.color(r.hex) : Qt.color(ss.th.surface), best = 1e9
        for (var rr = 0; rr < pRows; ++rr)
            for (var cc = 0; cc < pCols; ++cc) {
                var k = cellColour(cc, rr)
                var d = Math.pow(k.r - want.r, 2) + Math.pow(k.g - want.g, 2) + Math.pow(k.b - want.b, 2)
                if (d < best) { best = d; pc = cc; pr = rr }
            }
        hexBox.visible = true
        hexBox.forceActiveFocus()
    }
    function clean(t) {
        var x = (t || "").trim()
        if (x.charAt(0) !== "#") x = "#" + x
        return /^#[0-9a-fA-F]{6}$/.test(x) ? x : ""
    }
    function pickCell(dc, dr) {
        pc = (pc + dc + pCols) % pCols
        if (dr > 0 && pr === pRows - 1) { hexInput.forceActiveFocus(); hexInput.selectAll(); return }
        pr = Math.max(0, Math.min(pRows - 1, pr + dr))
        hexInput.text = cellColour(pc, pr).toString()
    }
    function closeHex(apply) {
        if (apply) backend.setColour(hexFor, hexInput.text)
        hexBox.visible = false
        hexFor = ""
        ss.forceActiveFocus()
    }
    function change(d) {
        if (page === "") return
        var r = curRows[cur]
        if (r && r.kind === "page") { activate(); return }
        if (r && (r.kind === "choice" || r.kind === "toggle" || r.id === "clearhist"))
            backend.stepSetting(r.id, d)
    }

    Keys.onPressed: (e) => {
        var k = e.key
        var n = ss.curRows.length
        e.accepted = true
        if (k === Qt.Key_Up) move(-1)
        else if (k === Qt.Key_Down) move(1)
        else if (k === Qt.Key_PageUp) { for (var a = 0; a < 5; ++a) move(-1) }
        else if (k === Qt.Key_PageDown) { for (var b = 0; b < 5; ++b) move(1) }
        else if (k === Qt.Key_Left) change(-1)
        else if (k === Qt.Key_Right) change(1)
        else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select) activate()
        else if (k === Qt.Key_Escape || k === Qt.Key_Back) back()
        else e.accepted = false
    }
    MouseArea { anchors.fill: parent; onClicked: ss.back() }

    // One centred column, the same width and look as Playlists and Layout.
    Column {
        id: panel
        // With the description card beside it, the pair is centred together.
        x: ss.wide ? (ss.width - width - ss.gap - ss.cardW) / 2 : (ss.width - width) / 2
        y: ss.fs * 2                         // the same top on every page
        width: ss.wide ? Math.min(ss.fs * 40, ss.width * 0.94 - ss.gap - ss.cardW)
                       : Math.min(ss.fs * 40, ss.width * 0.88)
        spacing: ss.fs * 0.4

        Text {
            text: ss.page === "" ? "Settings" : ss.pageInfo.label
            font.pixelSize: ss.fs * 1.9
            font.bold: true
            color: ss.th.text
        }
        Item {                               // always the same height, help or none
            width: parent.width
            height: ss.fs * 1.3
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: ss.page === "" ? "" : ss.pageInfo.help
                font.pixelSize: ss.fs * 0.85
                color: ss.th.muted
            }
        }
        Item { width: 1; height: ss.fs * 0.3 }

        ListView {
            id: lv
            ParallelAnimation {
                id: pageFade
                NumberAnimation { target: lv; property: "opacity"; from: 0; to: 1; duration: 240; easing.type: Easing.OutCubic }
                NumberAnimation { target: lv; property: "x"; from: ss.fs * 3; to: 0; duration: 280; easing.type: Easing.OutCubic }
            }
            Connections {                       // a page opening: its rows fade in
                target: ss
                function onPageChanged() { if (backend.motionOn) pageFade.restart() }
            }
            width: parent.width
            height: Math.min(ss.listH, ss.availH)
            clip: true
            spacing: ss.fs * 0.3 * ss.pad * ss.fit
            interactive: false
            highlightMoveDuration: 0
            model: ss.curRows
            currentIndex: ss.cur
            onCurrentIndexChanged: Qt.callLater(lv.follow)
            Connections { target: ss; function onCurChanged() { Qt.callLater(lv.follow) } }   // the binding to ss.cur is broken once rows change, so listen to it directly
            function follow() {
                // keep the chosen row on screen, with its heading when it has one just above it
                var i = ss.cur
                if (i < 0 || i >= ss.curRows.length) return
                var above = ss.curRows[i - 1]
                var top = ss.rowTop(above && above.kind === "header" ? i - 1 : i)
                var bottom = ss.rowTop(i) + ss.fs * ss.rowUnits(ss.curRows[i]) * ss.fit
                if (top < lv.contentY) lv.contentY = top
                else if (bottom > lv.contentY + lv.height) lv.contentY = bottom - lv.height
                if (i === 0 || lv.contentHeight <= lv.height) lv.contentY = 0
            }
        delegate: Rectangle {
            id: item
            readonly property bool here: index === ss.cur
            readonly property bool isReset: ss.page === "" ? modelData.id === "_reset" : modelData.kind === "reset"
            readonly property bool isPage: !isReset && (ss.page === "" || modelData.kind === "page")
            readonly property bool closeRow: false
            readonly property bool isHeader: !isPage && modelData.kind === "header"
            readonly property string kind: ss.page === "" ? "" : modelData.kind
            readonly property bool askAgain: isReset && ss.armed && here
            width: lv.width
            height: ss.fs * ss.rowUnits(modelData) * ss.fit
            radius: ss.cr * ss.fs * 0.5
            color: isHeader ? "transparent" : (askAgain ? ss.th.warn : (here ? ss.th.accent : ss.th.surface))

            Text {                       // a heading over the rows below it
                visible: item.isHeader
                anchors.left: parent.left
                anchors.leftMargin: ss.fs * 0.4
                anchors.bottom: parent.bottom
                anchors.bottomMargin: ss.fs * 0.15
                text: item.isHeader ? modelData.label : ""
                font.pixelSize: ss.fs * 1.05
                font.bold: true
                color: ss.th.accent
            }
            MouseArea {
                enabled: !item.isHeader
                anchors.fill: parent
                onClicked: { ss.cur = index; ss.activate() }
            }
            Text {                       // "Close"
                visible: item.closeRow
                anchors.centerIn: parent
                text: "Close"
                font.pixelSize: ss.fs * 1.2
                font.bold: true
                color: item.here ? ss.th.bg : ss.th.text
            }
            Column {
                visible: !item.closeRow && !item.isHeader
                anchors.verticalCenter: parent.verticalCenter
                x: ss.fs * 1.2
                width: parent.width - ss.fs * 2.4 - (item.kind === "choice" || item.kind === "toggle"
                                                     ? ss.fs * 0 : 0)
                spacing: ss.fs * 0.1
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: item.askAgain ? "Press OK again to reset"
                          : modelData.label + (item.isPage || item.isReset ? ""
                          : (modelData.value !== "" ? ":  " + modelData.value : ""))
                    font.pixelSize: ss.fs * 1.25
                    font.bold: true
                    color: item.here ? ss.th.bg : ss.th.text
                }
                Text {
                    visible: modelData.help !== "" && !ss.showCard && !item.isReset
                    width: parent.width
                    elide: Text.ElideRight
                    text: modelData.help
                    font.pixelSize: ss.fs * 0.85
                    color: item.here ? ss.th.bg : ss.th.muted
                }
            }
            Rectangle {                  // the colour, for a Custom colour row
                visible: !item.isPage && !!modelData.colour && modelData.hex !== ""
                anchors.right: parent.right
                anchors.rightMargin: ss.fs * (item.here ? 4.6 : 1.2)
                anchors.verticalCenter: parent.verticalCenter
                width: ss.fs * 2.2; height: ss.fs * 1.3
                radius: ss.cr * ss.fs * 0.3
                color: modelData.hex
                border.width: 2
                border.color: item.here ? ss.th.bg : ss.th.muted
            }
            Text {                       // a hint for what the keys do here
                visible: !item.closeRow && !item.isPage && item.here
                         && (item.kind === "choice" || item.kind === "toggle")
                anchors.right: parent.right
                anchors.rightMargin: ss.fs * 1.2
                anchors.verticalCenter: parent.verticalCenter
                text: "◀  ▶"
                font.pixelSize: ss.fs
                color: ss.th.bg
            }
            Text {
                visible: !item.closeRow && item.isPage
                anchors.right: parent.right
                anchors.rightMargin: ss.fs * 1.2
                anchors.verticalCenter: parent.verticalCenter
                text: "›"
                font.pixelSize: ss.fs * 1.6
                color: item.here ? ss.th.bg : ss.th.faint
            }
        }
    }
    }

    // What the chosen row does, in full: the rows only have room for a line.
    readonly property var curItem: ss.curRows[ss.cur] || null
    Rectangle {
        id: helpCard
        x: panel.x + panel.width + ss.gap
        // level with the first row (below a heading, if the page starts with one)
        y: panel.y + lv.y + (ss.curRows.length > 0 && ss.curRows[0].kind === "header"
                             ? ss.fs * 1.9 * ss.fit + lv.spacing : 0)
        width: ss.cardW
        height: helpCol.height + ss.fs * 1.8
        visible: ss.showCard && ss.curItem !== null && ss.curItem.help !== ""
        radius: ss.cr * ss.fs * 0.5
        color: ss.th.surface
        Column {
            id: helpCol
            x: ss.fs * 0.9
            y: ss.fs * 0.9
            width: parent.width - ss.fs * 1.8
            spacing: ss.fs * 0.5
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: ss.curItem ? ss.curItem.label : ""
                font.pixelSize: ss.fs * 1.15
                font.bold: true
                color: ss.th.text
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: ss.curItem ? ss.curItem.help : ""
                font.pixelSize: ss.fs * 0.95
                color: ss.th.muted
            }
        }
    }

    // The style, menu, preview and poster choices drawn small, under the card.
    LayoutShot {
        // only while a Layout row is chosen
        readonly property var ids: ["layout", "menusize", "previewsize", "previewside",
                                    "vodview", "postersize", "listrows", "listtext", "listwidth"]
        visible: ss.showCard && ss.curItem !== null && ids.indexOf(ss.curItem.id) >= 0
        th: ss.th
        fs: ss.fs
        cr: ss.cr
        vodMode: ss.page === "movies"
        x: helpCard.x
        y: (helpCard.visible ? helpCard.y + helpCard.height : helpCard.y) + ss.fs
        width: ss.cardW
        height: width * 9 / 16
    }

    // Choosing a Custom colour: arrows move over the swatches, Enter picks,
    // Down from the bottom row goes to the hex box to type a code.
    Rectangle {
        id: textBox
        visible: false
        anchors.fill: parent
        color: "#d9000000"
        z: 30
        MouseArea { anchors.fill: parent }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(ss.fs * 40, ss.width * 0.9)
            height: textCol.height + ss.fs * 2.4
            radius: ss.cr * ss.fs * 0.6
            color: ss.th.surface
            Column {
                id: textCol
                x: ss.fs * 1.2
                y: ss.fs * 1.2
                width: parent.width - ss.fs * 2.4
                spacing: ss.fs * 0.8
                Text { id: textTitle; font.pixelSize: ss.fs * 1.4; font.bold: true; color: ss.th.text }
                Rectangle {
                    width: parent.width
                    height: ss.fs * 2.8
                    radius: ss.cr * ss.fs * 0.5
                    color: ss.th.field
                    border.width: 3
                    border.color: ss.th.accent
                    TextInput {
                        id: textInput
                        anchors.fill: parent
                        anchors.leftMargin: ss.fs
                        anchors.rightMargin: ss.fs
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: ss.fs * 1.3
                        color: ss.th.text
                        selectionColor: ss.th.accent
                        clip: true
                        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                        Keys.onPressed: (e) => {
                            if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { ss.closeText(true); e.accepted = true }
                            else if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back) { ss.closeText(false); e.accepted = true }
                            else if (e.key === Qt.Key_Up || e.key === Qt.Key_Down) e.accepted = true
                        }
                    }
                    Text {
                        id: textExample
                        visible: textInput.text === ""
                        anchors.verticalCenter: parent.verticalCenter
                        x: ss.fs
                        font.pixelSize: ss.fs * 1.2
                        color: ss.th.faint
                    }
                }
                Text {
                    id: textHelp
                    width: parent.width
                    wrapMode: Text.Wrap
                    font.pixelSize: ss.fs * 0.9
                    color: ss.th.muted
                }
            }
        }
    }

    Rectangle {
        id: hexBox
        visible: false
        anchors.fill: parent
        color: "#d9000000"
        z: 10
        focus: visible
        MouseArea { anchors.fill: parent }
        Keys.onPressed: (e) => {
            var k = e.key
            e.accepted = true
            if (k === Qt.Key_Left) ss.pickCell(-1, 0)
            else if (k === Qt.Key_Right) ss.pickCell(1, 0)
            else if (k === Qt.Key_Up) ss.pickCell(0, -1)
            else if (k === Qt.Key_Down) ss.pickCell(0, 1)
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select) {
                hexInput.text = ss.cellColour(ss.pc, ss.pr).toString()
                ss.closeHex(true)
            }
            else if (k === Qt.Key_Escape || k === Qt.Key_Back) ss.closeHex(false)
            else e.accepted = false
        }
        Rectangle {
            id: pickPanel
            anchors.centerIn: parent
            width: Math.min(ss.fs * 40, ss.width * 0.94)
            height: pickCol.height + ss.fs * 2.4
            radius: ss.cr * ss.fs * 0.6
            color: ss.th.surface
            Column {
                id: pickCol
                x: ss.fs * 1.2
                y: ss.fs * 1.2
                width: parent.width - ss.fs * 2.4
                spacing: ss.fs * 0.8
                Text { id: hexTitle; font.pixelSize: ss.fs * 1.4; font.bold: true; color: ss.th.text }
                Item {
                    id: swatches
                    width: parent.width
                    readonly property real cell: width / ss.pCols
                    height: cell * ss.pRows
                    Repeater {
                        model: ss.pCols * ss.pRows
                        Rectangle {
                            readonly property int c: index % ss.pCols
                            readonly property int r: Math.floor(index / ss.pCols)
                            readonly property bool here: c === ss.pc && r === ss.pr && !hexInput.activeFocus
                            x: c * swatches.cell
                            y: r * swatches.cell
                            width: swatches.cell
                            height: swatches.cell
                            color: ss.cellColour(c, r)
                            border.width: here ? 3 : 0
                            border.color: "#ffffff"
                            z: here ? 2 : 0
                            scale: here ? 1.35 : 1
                            MouseArea {
                                anchors.fill: parent
                                onClicked: { ss.pc = c; ss.pr = r
                                             hexInput.text = ss.cellColour(c, r).toString()
                                             ss.closeHex(true) }
                            }
                        }
                    }
                }
                Row {
                    spacing: ss.fs
                    Rectangle {
                        width: ss.fs * 3; height: ss.fs * 2.6
                        radius: ss.cr * ss.fs * 0.4
                        color: ss.clean(hexInput.text) !== "" ? ss.clean(hexInput.text) : "transparent"
                        border.width: 2
                        border.color: ss.th.muted
                    }
                    Rectangle {
                        width: pickCol.width - ss.fs * 4
                        height: ss.fs * 2.6
                        radius: ss.cr * ss.fs * 0.5
                        color: ss.th.field
                        border.width: hexInput.activeFocus ? 3 : 1
                        border.color: hexInput.activeFocus ? ss.th.accent : ss.th.line
                        TextInput {
                            id: hexInput
                            anchors.fill: parent
                            anchors.leftMargin: ss.fs
                            anchors.rightMargin: ss.fs
                            verticalAlignment: TextInput.AlignVCenter
                            font.pixelSize: ss.fs * 1.3
                            color: ss.th.text
                            selectionColor: ss.th.accent
                            maximumLength: 7
                            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                            Keys.onPressed: (e) => {
                                if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) { ss.closeHex(true); e.accepted = true }
                                else if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back) { ss.closeHex(false); e.accepted = true }
                                else if (e.key === Qt.Key_Up) { hexBox.forceActiveFocus(); e.accepted = true }
                            }
                        }
                    }
                }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: "Arrows move   Enter picks   Down: type a hex code (#1a2b3c)   Esc cancels"
                    font.pixelSize: ss.fs * 0.9
                    color: ss.th.muted
                }
            }
        }
    }

    // The folder browser for the recording folder.
    Rectangle {
        id: browseBox
        visible: false
        anchors.fill: parent
        color: "#d9000000"
        z: 40
        focus: visible
        MouseArea { anchors.fill: parent }
        Keys.onPressed: (e) => {
            var k = e.key
            e.accepted = true
            var n = ss.browseItems.length
            if (k === Qt.Key_Up) browseList.currentIndex = Math.max(0, browseList.currentIndex - 1)
            else if (k === Qt.Key_Down) browseList.currentIndex = Math.min(n - 1, browseList.currentIndex + 1)
            else if (k === Qt.Key_PageUp) browseList.currentIndex = Math.max(0, browseList.currentIndex - 8)
            else if (k === Qt.Key_PageDown) browseList.currentIndex = Math.min(n - 1, browseList.currentIndex + 8)
            else if (k === Qt.Key_Home) browseList.currentIndex = 0
            else if (k === Qt.Key_End) browseList.currentIndex = n - 1
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select || k === Qt.Key_Right) {
                var it = ss.browseItems[browseList.currentIndex]
                if (k === Qt.Key_Right && it && (it.kind === "use" || it.kind === "new")) return
                ss.browseEnter()
            }
            else if (k === Qt.Key_Left || k === Qt.Key_Backspace) ss.browseUp()
            else if (k === Qt.Key_Slash || k === Qt.Key_T) { var r = ss.browseRow; ss.closeBrowse(); ss.openText(r) }
            else if (k === Qt.Key_Escape || k === Qt.Key_Back) ss.closeBrowse()
            else e.accepted = false
        }
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(ss.fs * 40, ss.width * 0.94)
            height: Math.min(ss.height - ss.fs * 4, ss.fs * 34)
            radius: ss.cr * ss.fs * 0.6
            color: ss.th.surface
            Column {
                x: ss.fs * 1.2
                y: ss.fs * 1.2
                width: parent.width - ss.fs * 2.4
                height: parent.height - ss.fs * 2.4
                spacing: ss.fs * 0.5
                Text { text: "Choose a recording folder"; font.pixelSize: ss.fs * 1.4; font.bold: true; color: ss.th.text }
                Text {
                    width: parent.width
                    elide: Text.ElideMiddle
                    text: ss.browsePath === "" ? "Pick where to start" : backend.shownPath(ss.browsePath)
                    font.pixelSize: ss.fs * 0.95
                    color: ss.th.accent
                }
                ListView {
                    id: browseList
                    width: parent.width
                    height: parent.height - ss.fs * 6.2
                    clip: true
                    model: ss.browseItems
                    currentIndex: 0
                    highlightMoveDuration: 0
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        width: browseList.width
                        height: ss.fs * 2.2
                        radius: ss.cr * ss.fs * 0.4
                        color: index === browseList.currentIndex ? ss.th.accent : "transparent"
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            x: ss.fs * 0.8
                            width: parent.width - ss.fs * 1.6
                            elide: Text.ElideRight
                            text: (modelData.kind === "dir" || modelData.kind === "place" ? "\u25B8  " : modelData.kind === "up" ? "\u25B4  " : "\u2713  ") + modelData.label
                            font.pixelSize: ss.fs * 1.1
                            font.bold: modelData.kind === "use" || modelData.kind === "new"
                            color: index === browseList.currentIndex ? "#ffffff" : ss.th.text
                        }
                        MouseArea { anchors.fill: parent; onClicked: { browseList.currentIndex = index; ss.browseEnter() } }
                    }
                }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: "Up / Down choose   Enter or Right opens   Left goes up   /  types a path   Esc cancels"
                    font.pixelSize: ss.fs * 0.9
                    color: ss.th.muted
                }
            }
        }
    }
}
