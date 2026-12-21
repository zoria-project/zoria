// Txt.qml — text using theme fonts and colors.
import QtQuick
import qs.config

Text {
    color: Theme.fg
    font.family: Theme.font
    font.pixelSize: Theme.fontNormal
    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
    verticalAlignment: Text.AlignVCenter
}
