// DeskWidgetWindow.qml — one desktop widget in a window of its own on the bottom layer, where its settings put it
// (services/DeskWidgets.qml). Hidden while the desktop is being edited: the edit overlay draws it then.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services

PanelWindow {
    id: root
    required property var modelData           // the widget's id
    readonly property var w: DeskWidgets.item(modelData)
    readonly property var target: {
        if (!w) return null
        return Quickshell.screens.find(s => s.name === w.screen) || Quickshell.screens[0] || null
    }
    screen: target
    visible: !!w && !!target && !DeskWidgets.editing
    anchors { top: true; left: true }
    margins { left: w ? w.x : 0; top: w ? w.y : 0 }
    implicitWidth: w ? w.w : 100
    implicitHeight: w ? w.h : 100
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "revish-widget"

    DeskWidget {
        anchors.fill: parent
        model: root.w || ({})
    }
}
