import QtQuick

// A film's own page: its picture, runtime and details, what the provider says about the file, and Play (and Watch trailer
// when the provider gave one). Left and Right choose, Enter does it, Back closes.
Rectangle {
    id: mi
    anchors.fill: parent
    visible: false
    color: th.bg

    property int fs: 20
    property real cr: 1
    property var th: ({bg: "#121214", text: "#ececf0", text2: "#b8b8c4", muted: "#8f8f9b", surface: "#26262b",
                       accent: "#58a6ff", faint: "#6a6a76"})
    property color selColor: th.accent
    property var d: ({})                    // backend.detail: the chosen film
    property int item: -1
    property int cur: 0
    // the provider's trailer, else (Settings > Movies and Shows > Trailers) a YouTube search; "" when switched off
    readonly property string trailer: d && d.title ? backend.trailerFor(d.title, d.year ? d.year : "", d.trailer ? d.trailer : "") : ""
    readonly property bool hasTrailer: trailer !== ""
    readonly property var buttons: hasTrailer ? ["Play", "Watch trailer"] : ["Play"]
    readonly property var rows: {
        var r = [], x = d || ({})
        if (x.duration) r.push({label: "Runtime", value: x.duration})
        if (x.released || x.year) r.push({label: "Released", value: x.released ? x.released : x.year})
        if (x.original) r.push({label: "Original title", value: x.original})
        if (x.genre) r.push({label: "Genre", value: x.genre})
        if (x.country) r.push({label: "Country", value: x.country})
        if (x.age) r.push({label: "Age rating", value: x.age})
        if (x.director) r.push({label: "Director", value: x.director})
        if (x.cast) r.push({label: "Cast", value: x.cast})
        if (x.added) r.push({label: "Added", value: x.added})
        return r
    }
    // only when the provider says more than the container (picture, sound, bitrate); a lone container tells nothing
    readonly property var fileRows: (d && d.fileRows && d.fileRows.length > 1) ? d.fileRows : []

    signal closed()
    signal resumeAsked(int index, string title, var options)

    function open(index) {
        item = index
        cur = 0
        backend.clearTrailerError()
        visible = true
        forceActiveFocus()
    }
    function close() { visible = false; closed() }
    function choose() {
        if (cur === 0) {
            var opts = backend.continueOptions(item)
            if (opts.length > 0) {              // stopped part way: the same question as for an episode
                resumeAsked(item, backend.continueTitle(item), opts)
                return
            }
            var n = item
            close()
            backend.playItem(n)
        } else if (hasTrailer) backend.playTrailer(trailer)
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: mi.close() }

    Keys.onPressed: (e) => {
        var k = e.key
        if (k === Qt.Key_Left) cur = Math.max(0, cur - 1)
        else if (k === Qt.Key_Right) cur = Math.min(buttons.length - 1, cur + 1)
        else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Select) choose()
        else if (k === Qt.Key_Escape || k === Qt.Key_Back || k === Qt.Key_Menu) close()
        e.accepted = true
    }

    Item {
        id: body
        anchors.fill: parent
        anchors.margins: mi.fs * 2.2

        Rectangle {
            id: poster
            x: parent.width - width             // on the right, as on a show's page
            width: Math.min(parent.width * 0.3, (parent.height - mi.fs * 2) * 2 / 3)
            height: width * 3 / 2
            radius: mi.cr * mi.fs * 0.6
            color: mi.th.surface
            clip: true
            RoundImage {
                anchors.fill: parent
                radius: poster.radius
                source: mi.d && mi.d.icon ? mi.d.icon : ""
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                sourceSize.height: 720
            }
        }

        Column {
            width: parent.width - poster.width - mi.fs * 2.5
            spacing: mi.fs * 0.7
            Item {                              // the title, with its rating beside it
                width: parent.width
                height: ttl.height
                Text {
                    id: ttlProbe
                    visible: false
                    text: ttl.text
                    font.pixelSize: mi.fs * 1.9
                    font.bold: true
                }
                Text {
                    id: ttl
                    width: Math.min(ttlProbe.implicitWidth, parent.width - (rate.visible ? rate.width + mi.fs * 1.2 : 0))
                    text: mi.d && mi.d.title ? mi.d.title : ""
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    font.pixelSize: mi.fs * 1.9
                    font.bold: true
                    color: mi.th.text
                }
                Text {
                    id: rate
                    visible: !!(mi.d && mi.d.rating)
                    x: ttl.width + mi.fs * 1.2
                    y: ttl.y + ttl.baselineOffset - baselineOffset
                    text: "★ " + (mi.d && mi.d.rating ? mi.d.rating : "")
                    font.pixelSize: mi.fs * 1.9
                    font.bold: true
                    color: mi.th.accent
                }
            }
            InfoRows {
                width: parent.width
                fs: mi.fs
                size: 1.0
                columns: 1
                labelWidth: mi.fs * 8
                rows: mi.rows
                labelColor: mi.th.text2
                valueColor: mi.th.text
            }
            Text {
                width: parent.width
                text: mi.d && mi.d.plot ? mi.d.plot : ""
                visible: text !== ""
                topPadding: mi.fs * 0.9             // a clear gap under the details
                wrapMode: Text.Wrap
                maximumLineCount: 5
                elide: Text.ElideRight
                font.pixelSize: mi.fs
                color: mi.th.muted
            }
            InfoRows {                          // what the provider says about the file, in the theme's colour
                visible: mi.fileRows.length > 0
                width: parent.width
                fs: mi.fs
                size: 0.95
                columns: 2
                rows: mi.fileRows
                labelColor: mi.th.text2
                valueColor: mi.th.accent
            }
            Row {
                spacing: mi.fs
                Repeater {
                    model: mi.buttons
                    Rectangle {
                        readonly property bool on: index === mi.cur
                        readonly property bool busy: index === 1 && backend.trailerBusy
                        width: label.width + mi.fs * 3 + (busy ? mi.fs * 1.8 : 0)
                        height: mi.fs * 2.6
                        radius: mi.cr * mi.fs * 0.5
                        color: on ? mi.selColor : mi.th.surface
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { mi.cur = index; mi.choose() }
                        }
                        Busy {
                            visible: parent.busy
                            size: mi.fs * 1.3
                            x: mi.fs * 1.2
                            anchors.verticalCenter: parent.verticalCenter
                            color: parent.on ? mi.th.bg : mi.th.text
                        }
                        Text {
                            id: label
                            anchors.centerIn: parent
                            anchors.horizontalCenterOffset: parent.busy ? mi.fs * 0.9 : 0
                            text: parent.busy ? "Loading trailer..." : (index === 0 ? "▶  " : "") + modelData
                            font.pixelSize: mi.fs * 1.1
                            font.bold: true
                            color: parent.on ? mi.th.bg : mi.th.text
                        }
                    }
                }
            }
            Text {                              // why the trailer would not play, where the button is
                visible: backend.trailerError !== ""
                width: parent.width
                wrapMode: Text.Wrap
                text: backend.trailerError
                font.pixelSize: mi.fs
                color: mi.th.warn ? mi.th.warn : "#ff8a80"
            }
        }
    }
}
