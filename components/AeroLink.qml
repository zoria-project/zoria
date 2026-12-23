import QtQuick
import qs.config

Text {
    id: root
    textFormat: Text.PlainText
    signal clicked()
    color: Theme.aeroLink
    font.family: "Noto Sans"
    font.pixelSize: 12
    font.underline: pointer.containsMouse || activeFocus
    wrapMode: Text.WordWrap
    activeFocusOnTab: true
    Accessible.role: Accessible.Link
    Accessible.name: text
    Accessible.onPressAction: clicked()
    Keys.onReturnPressed: clicked()
    Keys.onSpacePressed: clicked()
    MouseArea {
        id: pointer
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: { root.forceActiveFocus(Qt.MouseFocusReason); root.clicked() }
    }
}
