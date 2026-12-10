// Greeting.qml — the head of the tonal CONTROL (STANDARD): your picture (click it to choose another), a greeting for the
// time of day, the date written out, and the two ways out of here: the settings and close. The panel begins by
// addressing a person, not by naming a subsystem.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

RowLayout {
    id: root
    spacing: 12
    property date now: new Date()
    readonly property int hour: now.getHours()
    readonly property string greeting: hour < 5 ? "Good night" : hour < 12 ? "Good morning" : hour < 18 ? "Good afternoon" : "Good evening"
    signal closeRequested()

    Timer { interval: 30000; running: root.visible; repeat: true; triggeredOnStart: true; onTriggered: root.now = new Date() }

    AvatarDisc {
        size: Theme.px(56)
        interactive: true
        Accessible.name: "Choose your picture"
        onClicked: Avatar.pick()
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 1
        Text {
            Layout.fillWidth: true
            text: root.greeting + (Avatar.name !== "" ? ", " + Avatar.name : "")
            color: Theme.fg
            font.family: Theme.fontDisplay
            font.pixelSize: Theme.fontLarge + 2
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            Layout.fillWidth: true
            text: Avatar.status !== "" ? Avatar.status
                : Qt.formatDateTime(root.now, "dddd, d MMMM") + (Duties.todayLine !== "" ? "  ·  " + Duties.todayLine
                                                                 : SysMon.uptime > 0 ? "  ·  up " + SysMon.fmtUptime(SysMon.uptime) : "")
            color: Avatar.status !== "" ? Theme.critical : Theme.fgDim
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
        }
    }
    Btn { flat: true; label: Theme.g(0xF0493); fontSize: 16; implicitWidth: 36; Accessible.name: "Settings"; onClicked: { Panels.setOpen("cfg", true); Ui.closeSidebar() } }
    Btn { flat: true; label: Theme.gClose; fontSize: 16; implicitWidth: 36; Accessible.name: "Close"; onClicked: root.closeRequested() }
}
