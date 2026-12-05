// SettingCard.qml — a section card of the settings window: rows (SettingRow, SettingAction) stacked on one rounded panel.
import QtQuick
import qs.config

Rectangle {
    default property alias content: column.data
    implicitHeight: column.implicitHeight
    radius: Theme.radius
    color: Theme.bgAlt
    border.width: 1
    border.color: Theme.lineDim

    Column {
        id: column
        width: parent.width
    }
}
