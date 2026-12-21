// StrataRowLabel.qml — the head of a row in STRATA's day (StrataDay.qml): a swatch of the row's colour (or its
// hatching), the name, and a figure at the right (its minutes, or how many).
import QtQuick
import qs.config

Item {
    id: label
    property color swatch: "transparent"
    property bool hatched: false
    property string name: ""
    property string figure: ""
    Rectangle { visible: !label.hatched && label.swatch.a > 0; x: 2; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 2; color: label.swatch }
    StrataHatch { visible: label.hatched; x: 2; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8 }
    Text {
        x: label.swatch.a > 0 || label.hatched ? 16 : 2
        width: label.width - x - figureText.implicitWidth - 18
        anchors.verticalCenter: parent.verticalCenter
        text: label.name
        color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
        elide: Text.ElideRight
    }
    Text {
        id: figureText
        anchors.right: parent.right; anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        text: label.figure
        color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
    }
}
