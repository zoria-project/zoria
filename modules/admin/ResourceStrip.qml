// ResourceStrip.qml — resource usage across the top of the admin panel.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

RowLayout {
    id: root
    spacing: 0

    component Cell: Rectangle {
        id: cell
        default property alias content: inner.data
        property string title: ""
        Layout.fillWidth: true
        Layout.fillHeight: false
        Layout.preferredHeight: 78
        color: "transparent"
        border.width: 1
        border.color: Theme.lineDim
        ColumnLayout {
            id: inner
            anchors.fill: parent
            anchors.margins: 8
            spacing: 2
            Txt { text: cell.title; color: Theme.fgDim; font.pixelSize: 10; font.bold: true }
        }
    }

    Cell {
        title: "CPU  " + Math.round(SysMon.cpu * 100) + "%"
        AsciiBar { value: SysMon.cpu; nerdIcon: "󰍛"; cells: 18 }
        Sparkline { Layout.fillWidth: true; Layout.preferredHeight: 22; Layout.maximumHeight: 22; values: SysMon.cpuHist; maxValue: 1 }
    }
    Cell {
        title: "MEM  " + SysMon.fmtBytes(SysMon.memUsed) + " / " + SysMon.fmtBytes(SysMon.memTotal)
        AsciiBar { value: SysMon.mem; nerdIcon: "󰘚"; cells: 18 }
        Sparkline { Layout.fillWidth: true; Layout.preferredHeight: 22; Layout.maximumHeight: 22; values: SysMon.memHist; maxValue: 1 }
    }
    Cell {
        title: "SWAP " + (SysMon.swapTotal > 0 ? SysMon.fmtBytes(SysMon.swapUsed) + " / " + SysMon.fmtBytes(SysMon.swapTotal) : "none")
        AsciiBar { value: SysMon.swap; nerdIcon: "󰓡"; cells: 18 }
    }
    Cell {
        title: "DISK /  " + SysMon.fmtBytes(SysMon.diskUsed) + " / " + SysMon.fmtBytes(SysMon.diskTotal)
        AsciiBar { value: SysMon.disk; nerdIcon: "󰋊"; cells: 18 }
    }
    Cell {
        title: "NET  ↓" + SysMon.fmtBytes(SysMon.rxRate) + "/s  ↑" + SysMon.fmtBytes(SysMon.txRate) + "/s"
        Sparkline { Layout.fillWidth: true; Layout.preferredHeight: 16; Layout.maximumHeight: 16; values: SysMon.rxHist }
        Sparkline { Layout.fillWidth: true; Layout.preferredHeight: 16; Layout.maximumHeight: 16; values: SysMon.txHist; lineColor: Theme.fgDim }
    }
    Cell {
        Layout.fillWidth: false
        Layout.preferredWidth: 190
        title: "SYSTEM"
        Txt { text: "TEMP   " + (SysMon.temp > 0 ? Math.round(SysMon.temp) + "°C" : "-"); font.pixelSize: Theme.fontSmall; color: SysMon.temp > 90 ? Theme.critical : Theme.fg }
        Txt { text: "LOAD   " + SysMon.load; font.pixelSize: Theme.fontSmall }
        Txt { text: "UPTIME " + SysMon.fmtUptime(SysMon.uptime); font.pixelSize: Theme.fontSmall }
    }
}
