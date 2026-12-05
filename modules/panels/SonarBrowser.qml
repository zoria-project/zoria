// SonarBrowser.qml — SONAR's map as a column browser (the inspector look, SLAB WORKSPACE): programs, then the hosts the
// chosen one talks to, then the chosen host; a triangle where a column goes on, the chosen cell dark, the new hosts in
// the critical ink.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Item {
    id: browser
    implicitHeight: 230
    RowLayout {
    anchors.fill: parent
    spacing: 4

    component Column_: Rectangle {
        default property alias rows: list.data
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.fgDim
        clip: true
        Flickable {
            anchors.fill: parent; anchors.margins: 1
            contentHeight: list.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Column { id: list; width: parent.width }
        }
    }
    component Cell: Rectangle {
        id: cell
        property string text: ""
        property bool chosen: false
        property bool fresh: false
        property bool more: false
        signal picked()
        width: parent ? parent.width : 0
        height: 20
        color: chosen ? Theme.fgDim : "transparent"
        Txt {
            x: 6; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 24; elide: Text.ElideRight
            text: cell.text
            color: cell.chosen ? Theme.bgAlt : cell.fresh ? Theme.critical : Theme.fg
            font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall
        }
        Txt { visible: cell.more; anchors.right: parent.right; anchors.rightMargin: 5; anchors.verticalCenter: parent.verticalCenter; text: "▸"; color: cell.chosen ? Theme.bgAlt : Theme.fg; font.pixelSize: 10 }
        MouseArea { anchors.fill: parent; onClicked: cell.picked() }
    }

    Column_ {
        Repeater {
            model: Sonar.programs
            delegate: Cell {
                required property var modelData
                text: modelData.prog + "  (" + modelData.hosts + ")"
                chosen: Sonar.program === modelData.prog
                fresh: modelData.fresh
                more: true
                onPicked: { Sonar.program = modelData.prog; const first = Sonar.hostsOf(modelData.prog)[0]; Sonar.selected = first ? Sonar.key(first) : "" }
            }
        }
    }
    Column_ {
        Repeater {
            model: Sonar.program === "" ? [] : Sonar.hostsOf(Sonar.program)
            delegate: Cell {
                required property var modelData
                text: Sonar.label(modelData) + (modelData.new ? "  new" : "")
                chosen: Sonar.selected === Sonar.key(modelData)
                fresh: modelData.new
                more: true
                onPicked: Sonar.select(modelData)
            }
        }
    }
    Column_ {
        Column {
            x: 6; y: 4
            width: parent.width - 12
            spacing: 2
            visible: !!Sonar.selectedHost
            readonly property var h: Sonar.selectedHost
            Txt { width: parent.width; elide: Text.ElideRight; text: parent.h ? Sonar.label(parent.h) : ""; font.family: Theme.fontDisplay; font.bold: true; font.pixelSize: Theme.fontSmall + 1 }
            Repeater {
                model: parent.h ? [
                    parent.h.ip + "  :" + parent.h.ports.join(", ") + (parent.h.service ? "  " + parent.h.service : ""),
                    "↓ " + Sonar.rate(parent.h.rateIn) + "   ↑ " + Sonar.rate(parent.h.rateOut),
                    parent.h.conns + (parent.h.conns === 1 ? " connection" : " connections") + (parent.h.rtt !== null ? ", " + parent.h.rtt + " ms" : ""),
                    { lan: "on your network", private: "private network", internet: "the internet" }[parent.h.zone] || parent.h.zone,
                    "first seen " + Sonar.ago(parent.h.since)
                ] : []
                delegate: Txt {
                    required property var modelData
                    width: parent.width; elide: Text.ElideRight
                    text: modelData; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall; color: Theme.fg
                }
            }
        }
    }
}
}
