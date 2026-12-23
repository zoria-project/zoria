// QuickLookVideo.qml — a film in the quick look, loaded only when P was pressed (QtMultimedia; without it the frame stays).
import QtQuick
import QtMultimedia
import qs.services

Item {
    id: root
    property string file: ""
    MediaPlayer {
        id: player
        source: QuickLook.urlOf(root.file)
        videoOutput: out
        audioOutput: AudioOutput {}
        onSourceChanged: if (root.file !== "") play()
    }
    VideoOutput { id: out; anchors.fill: parent }
}
