// Txt.qml — text using theme fonts and colors. Plain unless a file says otherwise: a title with markup in it is letters
// (tests/test_qml_rules.py, StrangersWords).
import QtQuick
import qs.config

Text {
    textFormat: Text.PlainText
    color: Theme.fg
    font.family: Theme.font
    font.pixelSize: Theme.fontNormal
    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
    verticalAlignment: Text.AlignVCenter
}
