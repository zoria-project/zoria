// BarEdge.qml — three pixels along the edge a hiding bar stands on (Config.barVisibility): touching them brings it back.
import QtQuick
import Quickshell
import Quickshell.Wayland

PanelWindow {
    id: root
    property string edge: "top"
    property real from: 0                        // the part of the edge the bar takes
    property real to: 0
    readonly property alias touched: hover.hovered
    readonly property bool side: edge === "left" || edge === "right"
    anchors { top: edge !== "bottom"; bottom: edge !== "top"; left: edge !== "right"; right: edge !== "left" }
    exclusionMode: ExclusionMode.Ignore
    implicitWidth: 3; implicitHeight: 3
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.namespace: "zoria-bar-edge"
    mask: Region { x: root.side ? 0 : root.from; y: root.side ? root.from : 0; width: root.side ? 3 : root.to - root.from; height: root.side ? root.to - root.from : 3 }
    Item { anchors.fill: parent; HoverHandler { id: hover } }
}
