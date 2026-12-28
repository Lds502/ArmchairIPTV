import QtQuick
import QtMultimedia

// The small live preview in the guide's top corner. Loaded through a Loader
// so that a Qt without QtMultimedia only loses the preview, not the app.
Item {
    id: pv
    signal failed(string message)

    function play(url) {
        player.source = url
        player.play()
    }
    function stop() {
        player.stop()
        player.source = ""
    }

    MediaPlayer {
        id: player
        videoOutput: out
        audioOutput: AudioOutput { volume: 1.0 }
        onErrorOccurred: (error, errorString) => pv.failed(errorString)
    }
    VideoOutput {
        id: out
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectFit
    }
}
