// MicButton.qml — the microphone at the end of the launcher's field: held, or clicked and clicked again (services/Voice.qml).
import QtQuick
import qs.config
import qs.services
import qs.components

Txt {
    id: root
    property color ink: Theme.fgDim
    visible: Nox.engineThere && !Voice.launcherDeaf
    width: visible ? implicitWidth : 0
    text: Theme.gMic
    verticalAlignment: Text.AlignVCenter
    color: Voice.on && Voice.forLauncher ? Theme.critical : area.containsMouse ? Theme.fg : ink
    Accessible.role: Accessible.Button
    Accessible.name: "Speak"
    MouseArea {
        id: area
        anchors.fill: parent
        anchors.margins: -5
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onPressed: Voice.down()
        onReleased: Voice.up()
    }
}
