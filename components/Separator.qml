// Separator.qml — thin divider line.
import QtQuick
import qs.config

Rectangle {
    property bool vertical: true
    implicitWidth: vertical ? 1 : 10
    implicitHeight: vertical ? 10 : 1
    color: Theme.lineDim
}
