import QtQuick

// Labelled lines of information: "Audio:   AAC stereo". The label is quiet, the value is in the theme's colour.
// rows: [{label: "Audio", value: "AAC stereo"}, ...]; a row with no value is left out. With columns: 2 the short ones sit side by
// side and the long ones (languages, cast...) take a line to themselves.
Column {
    id: ir
    property var rows: []
    property int fs: 20
    property real size: 0.9                 // text size, in lines of the app's text size
    property int columns: 1
    property color labelColor: "#8f8f9b"
    property color valueColor: "#58a6ff"
    property real labelWidth: fs * 7.2
    property var longLabels: ["Audio languages", "Subtitles", "Cast", "Director", "Genre"]
    readonly property var shown: (rows || []).filter(function (r) { return !!r.value })
    readonly property var shortRows: columns > 1 ? shown.filter(function (r) { return longLabels.indexOf(r.label) < 0 }) : []
    readonly property var lineRows: columns > 1 ? shown.filter(function (r) { return longLabels.indexOf(r.label) >= 0 }) : shown
    readonly property real cellW: (width - grid.columnSpacing * (Math.max(1, columns) - 1)) / Math.max(1, columns)
    spacing: fs * 0.18
    Grid {
        id: grid
        columns: Math.max(1, ir.columns)
        columnSpacing: ir.fs * 1.2
        rowSpacing: ir.fs * 0.18
        visible: ir.shortRows.length > 0
        Repeater {
            model: ir.shortRows
            Row {
                spacing: ir.fs * 0.4
                Text {
                    width: ir.labelWidth
                    text: modelData.label + ":"
                    elide: Text.ElideRight
                    font.pixelSize: ir.fs * ir.size
                    color: ir.labelColor
                }
                Text {
                    width: ir.cellW - ir.labelWidth - ir.fs * 0.4
                    text: modelData.value
                    elide: Text.ElideRight
                    font.pixelSize: ir.fs * ir.size
                    color: ir.valueColor
                }
            }
        }
    }
    Repeater {
        model: ir.lineRows
        Row {
            spacing: ir.fs * 0.4
            Text {
                width: ir.labelWidth
                text: modelData.label + ":"
                elide: Text.ElideRight
                font.pixelSize: ir.fs * ir.size
                color: ir.labelColor
            }
            Text {
                width: ir.width - ir.labelWidth - ir.fs * 0.4
                text: modelData.value
                elide: Text.ElideRight
                font.pixelSize: ir.fs * ir.size
                color: ir.valueColor
            }
        }
    }
}
