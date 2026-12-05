// Txt.qml — text using theme fonts and colors.
import QtQuick
import qs.config

Text {
    color: Theme.fg
    font.family: Theme.font
    font.pixelSize: Theme.fontNormal
    verticalAlignment: Text.AlignVCenter
}
