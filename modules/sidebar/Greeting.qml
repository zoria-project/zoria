// Greeting.qml — the head of the tonal CONTROL (STANDARD): your picture (click it to choose another), a greeting for the
// time of day, the date written out, and the two ways out of here: the settings and close. The panel begins by
// addressing a person, not by naming a subsystem.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import "../../components/arcana.js" as Arcana

RowLayout {
    id: root
    spacing: 12
    property date now: new Date()
    readonly property int hour: now.getHours()
    readonly property string greeting: hour < 5 ? "Good night" : hour < 12 ? "Good morning" : hour < 18 ? "Good afternoon" : "Good evening"
    signal closeRequested()

    Timer { interval: 30000; running: root.visible; repeat: true; triggeredOnStart: true; onTriggered: root.now = new Date() }

    readonly property string trump: hour >= 6 && hour < 18 ? "sun" : "moon"
    Loader {                                    // the card of the hour (VESPER): the sun by day, the moon after it
        active: Config.arcana
        visible: active
        Layout.preferredWidth: 78
        Layout.preferredHeight: 117
        sourceComponent: ArcanaPlate { card: root.trump }
    }
    AvatarDisc {
        visible: !Config.arcana
        size: Theme.px(56)
        interactive: true
        Accessible.name: "Choose your picture"
        onClicked: Avatar.pick()
    }
    ColumnLayout {
        Layout.fillWidth: true
        spacing: Config.arcana ? 4 : 1
        Text {
            visible: Config.arcana
            textFormat: Text.PlainText
            text: Arcana.NUMBERS[root.trump] + " · " + Arcana.NAMES[root.trump].toUpperCase()
            color: Theme.alpha(Theme.amber, 0.7)
            font.family: Theme.fontDisplay
            font.pixelSize: 11
            font.letterSpacing: 2
        }
        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: root.greeting + (Avatar.name !== "" ? ", " + Avatar.name : "")
            color: Theme.fg
            font.family: Theme.fontDisplay
            font.pixelSize: Theme.fontLarge + (Config.arcana ? 6 : 2)
            font.weight: Config.arcana ? Font.Normal : Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: Avatar.status !== "" ? Avatar.status
                : Qt.formatDateTime(root.now, "dddd, d MMMM") + (Duties.todayLine !== "" ? "  ·  " + Duties.todayLine
                                                                 : SysMon.uptime > 0 ? "  ·  up " + SysMon.fmtUptime(SysMon.uptime) : "")
            color: Avatar.status !== "" ? Theme.critical : Theme.fgDim
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
        }
    }
    Btn { Layout.alignment: Config.arcana ? Qt.AlignTop : Qt.AlignVCenter; flat: true; label: Theme.g(0xF0493); fontSize: 16; implicitWidth: 36; Accessible.name: "Settings"; onClicked: { Panels.setOpen("cfg", true); Ui.closeSidebar() } }
    Btn { Layout.alignment: Config.arcana ? Qt.AlignTop : Qt.AlignVCenter; flat: true; label: Theme.gClose; fontSize: 16; implicitWidth: 36; Accessible.name: "Close"; onClicked: root.closeRequested() }
}
