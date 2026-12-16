// The row owns its thumbnail. Release the URL when the launcher closes.
import QtQuick
import qs.services

Item {
    id: thumb
    required property var entry
    readonly property string historyId: entry && entry.kind === "clip" && entry.image ? entry.id : ""
    readonly property string requested: visible && Ui.launcher ? historyId : ""
    property string png: ""
    visible: historyId !== ""
    onRequestedChanged: {
        png = ""
        if (requested) Clipboard.preview(thumb)
    }
    Image {
        anchors.fill: parent
        source: thumb.png ? "data:image/png;base64," + thumb.png : ""
        fillMode: Image.PreserveAspectFit
        cache: false
        smooth: true
        mipmap: true
    }
}
