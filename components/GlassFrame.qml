// GlassFrame.qml — glass border with an opaque body, for flyouts: GlassSurface frame (blur-capable) plus an
// inset body whose colour is `body`. Hand `blurRegion` to the owning window.
import QtQuick
import Quickshell
import qs.config

Item {
    id: root
    property color body: Theme.lightInk ? Theme.bgAlt : "#f7fafd"
    property int inset: 5
    property real radius: 8
    // where nothing blurs what is under the rim (Wayfire's blur reaches no popup), it is drawn solid rather than
    // showing the desktop sharp through the glass (P10)
    property bool opaqueRim: false
    default property alias content: slot.data
    readonly property Region blurRegion: glass.blurRegion
    GlassSurface { id: glass; anchors.fill: parent; radius: root.radius; tintAlpha: root.opaqueRim ? 1 : Config.glassTintAlpha }
    Rectangle {
        anchors.fill: parent; anchors.margins: root.inset
        radius: Math.max(2, root.radius - root.inset + 2)
        color: root.body
        border.width: 1; border.color: Theme.lightInk ? Theme.lineDim : "#8fa6c4"
    }
    Item { id: slot; anchors.fill: parent; anchors.margins: root.inset + 1 }
}
