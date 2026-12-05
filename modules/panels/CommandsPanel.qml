// CommandsPanel.qml — complete editor for CONTROL: sections, toggles and cards.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "commands"
    defaultWidth: 680
    defaultHeight: 520
    minWidth: 460
    minHeight: 300
    modern: true
    subtitle: "CONTROL layout · " + QuickToggles.visibleIds.length + " quick toggles · "
        + ControlBlocks.items.length + " custom blocks"

    Flickable {
        anchors.fill: parent
        contentHeight: editor.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ControlBlockEditor { id: editor; width: parent.width }
    }
}
