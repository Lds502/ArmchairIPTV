import QtQuick

// A small drawing of the screen that follows the Appearance (live TV) or
// Movies & Shows settings: the same numbers the real screens use.
Rectangle {
    id: shot
    property var th
    property real fs: 20
    property real cr: 1
    property bool vodMode: false
    readonly property real frac: backend.previewSize === "small" ? 0.24
        : backend.previewSize === "medium" ? 0.34
        : backend.previewSize === "large" ? 0.44
        : backend.previewSize === "huge" ? 0.55
        : (backend.layout === "cinema" ? 0.5 : 0.34)
    readonly property real gs: backend.menuSize === "xsmall" ? 0.7
        : backend.menuSize === "small" ? 0.85
        : (backend.menuSize === "large" ? 1.3 : 1.0)
    readonly property bool noPreview: backend.layout === "guide"
        readonly property real m: width * 0.03
        readonly property real pw: shot.noPreview ? 0 : width * shot.frac
        readonly property real ph: pw * 9 / 16
        readonly property real guideTop: m + (shot.noPreview ? 0 : ph) + m * 1.4
        readonly property real rowh: height * 0.069 * shot.gs
        radius: shot.cr * shot.fs * 0.4
        color: shot.th.field
        border.width: 1
        border.color: shot.th.line
        clip: true

        Rectangle {          // the preview
            visible: !shot.noPreview && !shot.vodMode
            x: backend.previewSide === "right" ? shot.width - width - shot.m : shot.m
            y: shot.m
            width: shot.pw
            height: shot.ph
            radius: 3
            color: "#000000"
            border.width: 1
            border.color: shot.th.line
            Text { anchors.centerIn: parent; text: "▶"; color: shot.th.muted
                   font.pixelSize: parent.height * 0.3 }
        }
        Column {             // the programme details beside it
            readonly property real avail: shot.width - shot.pw - shot.m * 3
            x: backend.previewSide === "right" ? shot.m : shot.m * 2 + shot.pw
            y: shot.m
            spacing: shot.height * 0.02
            visible: !shot.noPreview && !shot.vodMode && avail > shot.width * 0.1
            Rectangle { width: parent.avail * 0.8; height: shot.height * 0.035; radius: 2; color: shot.th.text }
            Rectangle { width: parent.avail * 0.5; height: shot.height * 0.02; radius: 2; color: shot.th.muted }
            Rectangle { width: parent.avail * 0.9; height: shot.height * 0.02; radius: 2; color: shot.th.faint }
        }
        Column {             // the guide's rows
            visible: !shot.vodMode
            x: shot.m
            y: shot.guideTop
            width: shot.width - shot.m * 2
            spacing: 1
            Repeater {
                model: Math.max(0, Math.floor((shot.height - shot.guideTop - shot.m) / (shot.rowh + 1)))
                Rectangle {
                    width: parent.width
                    height: shot.rowh
                    color: index === 0 ? shot.th.cellHi : shot.th.cell
                    radius: 2
                    Rectangle { x: 2; width: parent.width * 0.16; height: parent.height - 4; y: 2
                                radius: 2; color: shot.th.line }
                    Rectangle { x: parent.width * 0.2
                                width: parent.width * (backend.layout === "list" ? 0.5 : 0.3)
                                height: backend.layout === "list" ? parent.height * 0.4 : parent.height - 4
                                y: backend.layout === "list" ? parent.height * 0.12 : 2
                                radius: 2; color: index === 0 ? shot.th.accent : shot.th.line }
                    Rectangle { visible: backend.layout === "list"
                                x: parent.width * 0.2; y: parent.height * 0.62
                                width: parent.width * 0.3; height: parent.height * 0.14
                                radius: 2; color: shot.th.faint }
                    Rectangle { visible: backend.layout !== "list"
                                x: parent.width * 0.52; width: parent.width * 0.4; height: parent.height - 4; y: 2
                                radius: 2; color: shot.th.line }
                }
            }
        }

        Item {               // movies and shows: posters, or a list with its details
            id: vod
            visible: shot.vodMode
            anchors.fill: parent
            readonly property bool isList: backend.vodView === "list"
            readonly property real lf: backend.listWidth === "narrow" ? 0.4
                : backend.listWidth === "wide" ? 0.7 : backend.listWidth === "full" ? 1.0 : 0.55
            readonly property real rowFrac: backend.listRows === "xsmall" ? 0.09
                : backend.listRows === "small" ? 0.125 : backend.listRows === "large" ? 0.21
                : backend.listRows === "huge" ? 0.27 : 0.165
            readonly property real tk: backend.listText === "small" ? 0.6
                : backend.listText === "large" ? 1.4 : backend.listText === "huge" ? 1.8 : 1.0
            readonly property int cols: backend.posterSize === "xsmall" ? 8
                : backend.posterSize === "small" ? 6 : backend.posterSize === "large" ? 4
                : backend.posterSize === "huge" ? 3 : 5            // about half the real count
            readonly property real infoFrac: backend.vodInfo === "full" ? 0.3
                : backend.vodInfo === "medium" ? 0.2 : backend.vodInfo === "small" ? 0.1 : 0
            Rectangle {      // details above the posters
                visible: !vod.isList && vod.infoFrac > 0
                x: shot.m; y: shot.m
                width: shot.width - shot.m * 2
                height: shot.height * vod.infoFrac
                radius: 3; color: shot.th.cell
                Rectangle { x: parent.height * 0.1; y: parent.height * 0.1
                            width: parent.height * 0.5; height: parent.height * 0.8
                            radius: 2; color: shot.th.line }
                Rectangle { x: parent.height * 0.75; y: parent.height * 0.2
                            width: parent.width * 0.3; height: parent.height * 0.15
                            radius: 2; color: shot.th.text }
                Rectangle { x: parent.height * 0.75; y: parent.height * 0.5
                            width: parent.width * 0.5; height: parent.height * 0.1
                            radius: 2; color: shot.th.muted }
            }
            Grid {           // posters
                visible: !vod.isList
                columns: vod.cols
                spacing: shot.m * 0.5
                x: shot.m
                y: shot.m * 1.5 + shot.height * vod.infoFrac
                Repeater {
                    model: vod.cols * Math.max(1, Math.floor((shot.height - parent.y - shot.m)
                                                            / ((shot.width - shot.m * 2) / vod.cols * 1.5)))
                    Rectangle {
                        width: (shot.width - shot.m * 2 - (vod.cols - 1) * shot.m * 0.5) / vod.cols
                        height: width * 1.5
                        radius: 2
                        color: index === 0 ? shot.th.accent : shot.th.line
                    }
                }
            }
            Column {         // the list
                visible: vod.isList
                x: shot.m; y: shot.m
                spacing: 2
                width: (shot.width - shot.m * 2) * vod.lf
                Repeater {
                    model: Math.max(1, Math.floor((shot.height - shot.m * 2) / (shot.height * vod.rowFrac + 2)))
                    Rectangle {
                        width: parent.width
                        height: shot.height * vod.rowFrac
                        radius: 2
                        color: index === 0 ? shot.th.cellHi : shot.th.cell
                        Rectangle { x: 2; y: 2; height: parent.height - 4; width: height * 0.7
                                    radius: 2; color: shot.th.line }
                        Rectangle { x: parent.height * 0.85; y: parent.height * 0.5 - height / 2
                                    width: parent.width * 0.4; height: Math.min(parent.height * 0.5, parent.height * 0.2 * vod.tk)
                                    radius: 2; color: index === 0 ? shot.th.accent : shot.th.muted }
                    }
                }
            }
            Rectangle {      // the details beside the list
                visible: vod.isList && vod.lf < 1
                x: shot.m + (shot.width - shot.m * 2) * vod.lf + shot.m
                y: shot.m
                width: shot.width - x - shot.m
                height: shot.height - shot.m * 2
                radius: 3; color: shot.th.cell
                Rectangle { x: parent.width * 0.1; y: parent.width * 0.1
                            width: parent.width * 0.8; height: width * 0.6
                            radius: 2; color: shot.th.line }
            }
        }
    }


