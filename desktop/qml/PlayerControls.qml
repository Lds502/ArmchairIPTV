import QtQuick

// The on-screen controls over full-screen video: channel and programme, the progress bar and the transport buttons. Made in Main.qml with
//   app: root  categoryList: catList  videoHostItem: videoHost
Item {
    id: hud
    property var app                 // Main.qml's root item (colours, sizes, what is playing)
    property var categoryList        // the category list (its current row names the channel group)
    property var videoHostItem       // the video holder (the controls fade in as it grows)

    // One round button of the transport row (stop, previous, back, play/pause, forward, next, record)
    component HudBtn: Item {
        id: hb
        property int idx: 0
        property string kind: ""
        property string act: ""
        property real d: hud.app.fs * 2.5
        readonly property bool on: hud.app.hudFocus === idx
        width: d
        height: d
        scale: on ? 1.12 : 1
        Behavior on scale { enabled: hud.app.motion; NumberAnimation { duration: 90 } }
        Rectangle {
            anchors.fill: parent
            radius: width / 2
            color: hb.on ? hud.app.accent : (hov.containsMouse ? "#40ffffff" : "#26ffffff")
        }
        Glyph {
            anchors.centerIn: parent
            width: hb.d * 0.5
            kind: hb.kind
            col: hb.on ? hud.app.th.bg
                 : (hb.act === "fav" && backend.current.fav ? "#ffd24c"
                    : (hb.act === "rec" && backend.recording ? "#ff4d4d" : "#ffffff"))
        }
        MouseArea {
            id: hov
            anchors.fill: parent
            hoverEnabled: true
            onClicked: { hud.app.hudFocus = hb.idx; hud.app.transport(hb.act) }
        }
    }

    z: 30
    anchors.fill: parent
    visible: app.full && app.hudOn
    opacity: videoHostItem.p < 1 ? Math.max(0, (videoHostItem.p - 0.7) / 0.3) : 1      // the controls come in once the picture is nearly full size
    readonly property var o: backend.overlay
    readonly property var cur: backend.current
    readonly property bool vod: !!cur && cur.vod
    readonly property real now: { var t = backend.position; return Date.now() / 1000 }
    readonly property bool hasNow: !vod && o.nowStart !== undefined
    readonly property var cv: backend.catchupView
    readonly property bool hasCu: !!cv && cv.wall !== undefined && cv.stop > cv.start
    readonly property real span: hasCu ? cv.stop - cv.start
                                 : vod ? backend.duration
                                     : (hasNow ? o.nowStop - o.nowStart : 0)
    // mpv reports the place about once a second, and each report is a little late or early. Between reports the bar carries on at normal
    // speed, and it only ever moves forward on its own: a late report never pulls it back. A jump (a seek, a pause, a new picture) is followed at once.
    readonly property real placeNow: hasCu ? cv.wall - cv.start : (vod ? backend.scrubPos : 0)
    property real placeShown: 0
    property real stampAt: Date.now()
    property bool wasSteady: false
    property real lastFresh: -1
    // The true place read from the backend now, not through the placeNow binding: the signal that calls restartSmooth can arrive before that
    // binding has taken the new value, and then the bar was set back to the place of a second ago (a step back of up to a second, once a second).
    function freshPlace() {
        var c = backend.catchupView
        var cu = !!c && c.wall !== undefined && c.stop > c.start
        return cu ? c.wall - c.start : (vod ? backend.scrubPos : 0)
    }
    function restartSmooth() { placeShown = freshPlace(); lastFresh = placeShown; stampAt = Date.now() }
    Connections {
        target: backend
        function onScrubMoved() { hud.restartSmooth() }   // the stored place follows the seek, so steady play afterwards starts from the right place
        function onFrameChanged() { hud.restartSmooth() }  // a new picture starts from its own start
        function onPlayerChanged() {
            // Also at the moment play carries on after a pause: the clock the bar runs on was last set before the pause, so without this the
            // bar read a long gap since then and jumped ahead of the picture, then waited for it.
            var s = backend.steadyPlay()
            if (!s || !hud.wasSteady) hud.restartSmooth()
            if (s && !hud.wasSteady) hud.shownFrac = hud.frac     // the first picture of a recording that does not start at 0 (it began at 3.7 s of 50 s): the bar is put there, it does not slide there
            hud.wasSteady = s
        }
    }
    // A timer, not a FrameAnimation: a FrameAnimation fires on every screen refresh, and each one makes Qt draw the whole window again, the 4K picture
    // included. On a small graphics chip that cost about a fifth of the pictures in the first seconds of a play (while the controls are up). The bar
    // moves far less than a pixel in a tenth of a second, so ten times a second looks the same.
    Timer {
        // A short recording (a few minutes) moves the handle several pixels in a tenth of a second, which showed as steps; there it is read 30 times a second.
        interval: hud.span > 0 && hud.span < 900 ? 33 : 100; repeat: true
        running: app.motion && hud.visible && (hud.vod || hud.hasCu)
        onTriggered: {
            // The place is read from the backend here, every tenth of a second, not taken from the once-a-second signal: that signal comes
            // when the whole second changes, which is later than the place itself, and the bar then jumped forward to meet it.
            var steady = backend.steadyPlay()
            var f = hud.freshPlace()
            var now = Date.now()
            if (f !== hud.lastFresh || !steady) { hud.lastFresh = f; hud.stampAt = now }     // the time since the place last moved (from now, while not playing)
            var cand = steady ? f + Math.min(1.0, (now - hud.stampAt) / 1000) : f
            if (!steady || Math.abs(cand - hud.placeShown) > 2.5 || cand > hud.placeShown) hud.placeShown = cand
        }
    }
    // While a live channel is being wound back the place comes straight from the scrub: the smoothing keeps a stored place of its own, and at the
    // moment the first press switches the bar over to the programme being wound back into it still holds the old 0, so the bar dipped to the start
    // for a frame and then eased back up (the bounce in the screen recording).
    readonly property bool smoothing: app.motion && hud.visible && (vod || hasCu) && backend.rewindPending <= 0
    readonly property real place: smoothing && backend.steadyPlay() ? placeShown : placeNow   // a seek or a pause uses the true place at once (no timer in between)
    readonly property real done: hasCu ? Math.max(0, Math.min(span, place))
                                 : vod ? Math.min(backend.duration > 0 ? backend.duration : 1e12, place)
                                     : (hasNow ? Math.max(0, now - o.nowStart - backend.rewindPending) : 0)
    readonly property real frac: span > 0 ? Math.max(0, Math.min(1, done / span)) : 0
    // What is drawn eases towards frac on every frame (an exponential follower, so it does not
    // depend on when the presses arrive): scrubbing glides instead of stepping, and a press mid-move
    // only changes where it is heading. Instant with Animations off.
    property real shownFrac: 0
    onFracChanged: if (!app.motion || (backend.steadyPlay() && Math.abs(frac - shownFrac) < 0.002)) shownFrac = frac   // steady play follows at once; a seek always glides
    onVisibleChanged: if (visible) { shownFrac = frac; restartSmooth() }   // the controls come up on the real place, not where they were last time
    FrameAnimation {
        running: app.motion && hud.visible && Math.abs(hud.frac - hud.shownFrac) > 0.00002
        onTriggered: {
            var a = 1 - Math.exp(-frameTime * 12)
            hud.shownFrac += (hud.frac - hud.shownFrac) * a
        }
    }

    function clock(s) {
        s = Math.max(0, Math.round(s))
        var h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, r = s % 60
        return (h > 0 ? h + ":" + app.pad(m) : m) + ":" + app.pad(r)
    }

    // top bar
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        height: app.fs * 4
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.8 * app.veil) }
            GradientStop { position: 1; color: "#00000000" }
        }
    }
    Text {
        x: app.fs * 2
        y: app.fs
        text: hud.vod ? "" : (backend.categories[categoryList.currentIndex]
                              ? backend.categories[categoryList.currentIndex].name : "")
        font.pixelSize: app.fs * 1.3
        color: app.hv.text
    }
    Text {
        anchors.right: parent.right
        anchors.rightMargin: app.fs * 2
        y: app.fs
        text: Qt.formatTime(new Date(hud.now * 1000), app.clockFmt)
        font.pixelSize: app.fs * 1.3
        color: app.hv.text
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: app.fs * 3
        visible: backend.typed !== ""
        text: backend.typed
        font.pixelSize: app.fs * 3
        font.bold: true
        color: "#ffffff"
    }

    // bottom panel
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: panel.height + app.fs * 9
        gradient: Gradient {
            GradientStop { position: 0; color: "#00000000" }
            GradientStop { position: 0.55; color: Qt.rgba(0, 0, 0, 0.85 * app.veil) }
            GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.96 * app.veil) }
        }
    }
    Item {
        id: panel
        readonly property real infoBottom: Math.max(logoCard.visible ? logoCard.height : 0,
                                                     infoCol.height)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: app.fs * 2.5
        anchors.rightMargin: app.fs * 2.5
        anchors.bottomMargin: app.fs * 1.5
        height: infoBottom + app.fs * 0.9 + app.fs * 1.6 + app.fs * 0.6 + app.fs * 3.1

        Rectangle {
            id: logoCard
            width: app.fs * 6.5
            height: width
            y: Math.max(0, (infoCol.height - height) / 2 - app.fs * 0.55)     // level with the text beside it
            radius: app.cr * app.fs * 0.7
            color: "#1fffffff"
            visible: logo.status === Image.Ready
            Image {
                id: logo
                anchors.fill: parent
                anchors.margins: app.fs * 0.6
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                source: hud.cur ? hud.cur.icon : ""
                sourceSize.height: 270
            }
        }
        Column {
            id: infoCol
            x: logoCard.visible ? logoCard.width + app.fs * 1.6 : 0
            width: parent.width - x
            spacing: app.fs * 0.35
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: hud.hasCu ? (hud.cv.title !== "" ? hud.cv.title : hud.cur.name)
                      : hud.vod ? hud.cur.name
                              : (hud.o.now !== undefined ? hud.o.now : hud.cur.name)
                font.pixelSize: app.fs * 2.3
                font.bold: true
                color: "#ffffff"
            }
            Row {
                spacing: app.fs
                visible: hud.hasNow || hud.hasCu
                Text {
                    visible: hud.hasCu
                    text: hud.hasCu ? app.hhmm(hud.cv.start) + " – " + app.hhmm(hud.cv.stop)
                                      + "   (catch-up)" : ""
                    font.pixelSize: app.fs * 1.15
                    color: app.hv.text2
                }
                Text {
                    visible: !hud.hasCu
                    text: hud.hasNow ? app.hhmm(hud.o.nowStart) + " – "
                                       + app.hhmm(hud.o.nowStop) : ""
                    font.pixelSize: app.fs * 1.15
                    color: app.hv.text2
                }
                Text {
                    text: hud.hasNow ? Math.max(0, Math.round((hud.o.nowStop - hud.now) / 60)) + " min" : ""
                    font.pixelSize: app.fs * 1.15
                    color: app.hv.text2
                }
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                visible: !hud.vod && hud.o.next !== undefined
                text: hud.o.next !== undefined
                      ? "Next   " + app.hhmm(hud.o.nextStart) + "   " + hud.o.next : ""
                font.pixelSize: app.fs * 1.05
                color: app.hv.muted
            }
            Row {
                spacing: app.fs * 0.7
                topPadding: app.fs * 0.2
                Text {
                    visible: !hud.vod && hud.cur && hud.cur.num > 0
                    text: hud.cur && hud.cur.num > 0 ? hud.cur.num + "   " + hud.cur.name : ""
                    font.pixelSize: app.fs * 1.05
                    font.bold: true
                    color: app.hv.text
                }
                Repeater {
                    model: backend.badges
                    Rectangle {
                        width: chip.width + app.fs * 0.9
                        height: chip.height + app.fs * 0.35
                        radius: 4
                        color: "transparent"
                        border.width: 1
                        border.color: "#66ffffff"
                        Text {
                            id: chip
                            anchors.centerIn: parent
                            text: modelData
                            font.pixelSize: app.fs * 0.8
                            color: app.hv.text2
                        }
                    }
                }
            }
        }

        // seek bar
        Item {
            id: seek
            anchors.left: parent.left
            anchors.right: parent.right
            y: panel.infoBottom + app.fs * 0.9
            height: app.fs * 1.6
            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: hud.span > 0 ? hud.clock(hud.done) : ""
                font.pixelSize: app.fs * 0.95
                color: app.hv.text2
            }
            Rectangle {
                id: track
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: app.fs * 5
                anchors.rightMargin: app.fs * 5
                anchors.verticalCenter: parent.verticalCenter
                height: app.hudFocus === 10 ? 9 : 5
                radius: 5
                color: "#40ffffff"
                Behavior on height { enabled: app.motion; NumberAnimation { duration: 90 } }
                Rectangle { height: parent.height; radius: 5
                            color: app.hudFocus === 10 ? app.accent : "#ffffff"
                            width: parent.width * hud.shownFrac }
                Rectangle {
                    width: app.hudFocus === 10 ? app.fs * 1.4 : app.fs * 0.95
                    height: width; radius: width / 2
                    color: app.hudFocus === 10 ? app.accent : "#ffffff"
                    border.width: app.hudFocus === 10 ? 3 : 0
                    border.color: "#ffffff"
                    anchors.verticalCenter: parent.verticalCenter
                    x: parent.width * hud.shownFrac - width / 2
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -app.fs * 0.6
                    enabled: hud.vod && hud.span > 0
                    onClicked: (m) => {
                        var f = Math.max(0, Math.min(1, m.x / width))
                        if (hud.hasCu) backend.seekWall(hud.cv.start + hud.span * f)
                        else backend.seekTo(hud.span * f)
                        app.showHud()
                    }
                }
            }
            Text {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: hud.span > 0 ? hud.clock(hud.span) : ""
                font.pixelSize: app.fs * 0.95
                color: app.hv.text2
            }
        }

        // LIVE / PAUSED and REC: the left end of the bottom row, level
        // with the buttons.
        Row {
            anchors.left: parent.left
            y: seek.y + seek.height + app.fs * 0.6 + (app.fs * 2.5 - height) / 2
            spacing: app.fs * 0.6
            HudBtn { idx: 11; kind: "stop"; act: "stop" }
        }

        // controls: Left / Right move along them, Enter presses
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            y: seek.y + seek.height + app.fs * 0.6
            spacing: app.fs * 0.8
            HudBtn { idx: 1; kind: "prev"; act: "prev" }
            HudBtn { idx: 2; kind: "back"; act: "back" }
            HudBtn { idx: 3; kind: backend.paused ? "play" : "pause"; act: "pause"; d: app.fs * 3.1 }
            HudBtn { idx: 4; kind: "fwd"; act: "fwd" }
            HudBtn { idx: 5; kind: "next"; act: "next" }
        }
        Row {
            anchors.right: parent.right
            y: seek.y + seek.height + app.fs * 0.6 + app.fs * 0.3
            spacing: app.fs * 0.6
            Rectangle {
                id: liveBadge
                y: (app.fs * 2.5 - height) / 2
                readonly property bool cu: backend.current.catchup === true
                visible: !hud.vod || cu
                width: liveTxt.width + app.fs * 1.4
                height: liveTxt.height + app.fs * 0.5
                radius: 4
                // Live only at the live edge: a few seconds behind still
                // counts, a pause or a rewind shows how far behind it is.
                readonly property real lag: { var p = backend.position; return backend.behind }
                readonly property bool late: cu || backend.paused || lag >= 8
                color: late ? "#8a6d00" : "#c62828"
                border.width: app.hudFocus === 0 ? 3 : 0
                border.color: "#ffffff"
                scale: app.hudFocus === 0 ? 1.1 : 1
                Behavior on scale { enabled: app.motion; NumberAnimation { duration: 90 } }
                Text {
                    id: liveTxt
                    anchors.centerIn: parent
                    text: liveBadge.cu ? "CATCH-UP"
                          + (hud.hasCu && hud.cv.behind >= 60 ? "  \u2212" + hud.clock(hud.cv.behind) : "")
                          + "  \u25B6 LIVE"
                          : liveBadge.late
                          ? (backend.paused ? "PAUSED" : "BEHIND") + (liveBadge.lag >= 8
                                ? "  \u2212" + hud.clock(liveBadge.lag) : "")
                          : "LIVE"
                    font.pixelSize: app.fs * 0.9
                    font.bold: true
                    color: "#ffffff"
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { app.hudFocus = 0; app.transport("live") }
                }
            }
            Rectangle {
                visible: backend.recording
                y: (app.fs * 2.5 - height) / 2
                width: recTxt.width + app.fs * 1.4
                height: recTxt.height + app.fs * 0.5
                radius: 4
                color: "#40ff4d4d"
                border.width: 1
                border.color: "#ff4d4d"
                Text {
                    id: recTxt
                    anchors.centerIn: parent
                    text: "\u25cf REC"
                    font.pixelSize: app.fs * 0.9
                    font.bold: true
                    color: "#ff8080"
                }
            }
            HudBtn { idx: 6; kind: "rec"; act: "rec"; visible: !(backend.current.vod && !backend.current.catchup) }   // recording is live TV only
            HudBtn { idx: 7; kind: "tracks"; act: "tracks" }
            HudBtn { idx: 8; kind: "star"; act: "fav" }
        }
    }
}
