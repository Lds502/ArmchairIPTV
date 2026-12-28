import QtQuick

// A full screen that is built the first time it is asked for: get().open(), and shown says whether it is open.
Loader {
    anchors.fill: parent
    active: false
    readonly property bool shown: item !== null && item.visible
    function get() { active = true; return item }
}
