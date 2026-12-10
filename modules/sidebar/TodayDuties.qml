// TodayDuties.qml — CONTROL: what is still to do today, from STRATA's checklist (services/Duties.qml; ROADMAP 76). Shown
// only while something is open: up to five rows, a click ticks one, the heading opens STRATA on today.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

ColumnLayout {
    id: root
    spacing: 4
    readonly property string day: Journal.today
    readonly property var open: {
        Duties.tasks; Duties.habits
        return Duties.tasksOn(day).filter(t => !t.done).map(t => ({ id: t.id, text: t.text, at: t.at, habit: false, late: Duties.late(t, day) }))
            .concat(Duties.habitsOn(day).filter(h => !h.checks[day]).map(h => ({ id: h.id, text: h.text, at: h.at, habit: true, late: false })))
    }
    visible: open.length > 0

    RowLayout {
        Layout.fillWidth: true
        Txt { Layout.fillWidth: true; text: Theme.say("TODAY") + "  ·  " + root.open.length + " to do"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
        Btn { label: "STRATA"; flat: true; fontSize: 10; onClicked: { Ui.closeSidebar(); Journal.openDay(root.day) } }
    }
    Repeater {
        model: root.open.slice(0, 5)
        Item {
            id: row
            required property var modelData
            Layout.fillWidth: true
            implicitHeight: Theme.px(24)
            Accessible.role: Accessible.CheckBox
            Accessible.name: modelData.text
            MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Duties.toggle(row.modelData.id, root.day) }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 14; height: 14; radius: row.modelData.habit ? 7 : 2
                color: "transparent"
                border.width: 1; border.color: over.containsMouse ? Theme.accent : Theme.fgDim
            }
            Txt {
                x: 22; width: parent.width - 22 - (when.visible ? when.width + 8 : 0)
                anchors.verticalCenter: parent.verticalCenter
                text: row.modelData.text
                elide: Text.ElideRight
                color: row.modelData.late ? Theme.amber : Theme.fg
                font.pixelSize: Theme.fontSmall
            }
            Txt {
                id: when
                visible: row.modelData.at !== ""
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                text: row.modelData.at
                color: Theme.fgDim; font.pixelSize: Math.max(10, Theme.fontSmall - 1)
            }
        }
    }
    Txt { visible: root.open.length > 5; text: "+" + (root.open.length - 5) + " more"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall - 1 }
}
