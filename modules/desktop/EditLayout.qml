// EditLayout.qml — a layout to start from, as a small picture of the screen (DeskWidgets.layouts; modules/desktop/EditShelf.qml).
import QtQuick
import qs.config

Rectangle {
    id: root
    property string layout: ""
    color: "transparent"; border.width: 1; border.color: Theme.fgDim
    component Bit: Rectangle { color: Theme.fg }
    readonly property int m: 4
    Bit { visible: root.layout === "topdock" || root.layout === "rail"; x: root.m; y: root.m; width: root.width - 2 * root.m; height: 4 }
    Row { visible: root.layout === "islands"; x: root.m; y: root.m; spacing: 4; Repeater { model: 3; Bit { width: (root.width - 2 * root.m - 8) / 3; height: 4 } } }
    Bit { visible: root.layout === "taskbar"; x: root.m; y: root.height - 9; width: root.width - 2 * root.m; height: 5 }
    Bit { visible: root.layout === "sidebar"; x: root.m; y: root.m; width: 5; height: root.height - 2 * root.m }
    Bit { visible: root.layout === "rail"; x: root.m; y: 14; width: 5; height: root.height - 24 }
    Bit { visible: ["islands", "topdock", "sidebar"].indexOf(root.layout) >= 0; x: root.width * 0.32; y: root.height - 9; width: root.width * 0.36; height: 5 }
}
