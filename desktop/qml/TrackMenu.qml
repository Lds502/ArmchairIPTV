import QtQuick

// The menu for audio, subtitles, favourites, info and so on over full-screen video. Made in Main.qml with  app: root  and  refreshTimer: menuTimer.
Rectangle {
    id: trackMenu
    property var app            // Main.qml's root item (colours, sizes, the menu's state)
    property var refreshTimer   // restarted after a choice so the list reads mpv's new answer
    property alias menuList: menuList
    z: 35
    visible: app.full && app.menuOn
    anchors.right: parent.right
    anchors.rightMargin: app.fs * 2
    anchors.verticalCenter: parent.verticalCenter
    width: app.fs * 38
    height: app.fs * 24
    radius: app.cr * app.fs * 0.8
    color: app.fade(app.hv.popup)
    border.width: 1
    border.color: "#33ffffff"
    Row {
        id: tabs
        x: app.fs * 1.2
        y: app.fs * 0.9
        spacing: app.fs * 1.5
        Repeater {
            model: app.menuNames
            Column {
                spacing: 4
                Text {
                    text: modelData
                    font.pixelSize: app.fs * 1.2
                    font.bold: app.menuTab === index
                    color: app.menuTab === index ? "#ffffff" : app.hv.muted
                }
                Rectangle {
                    width: parent.width
                    height: 3
                    radius: 1
                    color: app.menuTab === index ? app.accent : "transparent"
                }
            }
        }
    }
    ListView {
        id: menuList
        x: app.fs * 0.8
        y: app.fs * 3.6
        width: parent.width - app.fs * 1.6
        height: parent.height - y - app.fs * 0.8
        clip: true
        model: app.menuRows
        currentIndex: app.menuIdx
        highlightMoveDuration: 0
        delegate: Rectangle {
            width: menuList.width
            height: app.fs * 2.4
            radius: app.cr * app.fs * 0.4
            readonly property bool cur: index === app.menuIdx
            color: cur ? app.accent : "transparent"
            Text {
                anchors.fill: parent
                anchors.leftMargin: app.fs * 0.8
                anchors.rightMargin: app.fs * 2.4
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                text: app.menuTab === 4 && index < app.menuLive.length ? app.menuLive[index] : modelData.label
                font.pixelSize: app.fs * 1.05
                color: parent.cur ? app.hv.bg : app.hv.text
            }
            Text {
                anchors.right: parent.right
                anchors.rightMargin: app.fs * 0.8
                anchors.verticalCenter: parent.verticalCenter
                visible: modelData.on
                text: "●"
                font.pixelSize: app.fs
                color: parent.cur ? app.hv.bg : app.accent
            }
            MouseArea {
                anchors.fill: parent
                onClicked: { app.menuIdx = index
                             if (modelData.id !== -1 || app.menuTab === 5)
                                 backend.selectTrack(app.menuKinds[app.menuTab], modelData.id)
                             refreshTimer.restart() }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: app.fs * 3
            width: parent.width - app.fs * 2
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            visible: app.menuRows.length === 0 || (app.menuTab === 2 && app.menuRows.length === 1)
            text: app.menuTab === 2 ? "This stream has no subtitle tracks."
                  : app.menuTab === 3 ? "Favourites are for live channels."
                  : "None available"
            font.pixelSize: app.fs
            color: app.hv.muted
        }
    }
}
