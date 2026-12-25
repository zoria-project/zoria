// DiagPanel.qml — "cyberbrain diagnostics": cpu cores, thermals, fans, gpu, battery, memory.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "diag"
    defaultWidth: 560
    defaultHeight: 680
    minWidth: 420

    readonly property var d: Diag.snapshot
    subtitle: d ? d.host + " · " + d.kernel + " · up " + SysMon.fmtUptime(d.uptime) : "reading sensors…"

    function pct(v) { return v === null || v === undefined ? "—" : Math.round(v * 100) + "%" }
    function heat(c, high) {
        const h = high && high > 40 ? high : 95
        return c >= h - 5 ? Theme.critical : c >= h - 20 ? Theme.amber : Theme.fg
    }
    function gb(b) { return b ? (b / 1073741824).toFixed(1) + "G" : "—" }
    function batteryIcon(v) {
        const icons = ["󰂎", "󰁺", "󰁻", "󰁼", "󰁽", "󰁾", "󰁿", "󰂀", "󰂁", "󰂂", "󰁹"]
        return icons[Math.max(0, Math.min(10, Math.round((Number(v) || 0) * 10)))]
    }

    // one "LABEL [|||···] value" line
    component Meter: RowLayout {
        id: m
        property string label: ""
        property real value: 0
        property string text: ""
        property string nerdIcon: "󰓅"
        property color tint: Theme.fg
        spacing: 8
        Txt { Layout.preferredWidth: 118; text: m.label; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
        AsciiBar { Layout.fillWidth: true; Layout.preferredWidth: 1; clip: true; value: m.value; nerdIcon: m.nerdIcon; cells: Math.max(6, Math.floor(width / 6.8) - 2); color: m.tint }
        Txt { Layout.preferredWidth: 92; horizontalAlignment: Text.AlignRight; text: m.text; color: m.tint; font.pixelSize: Theme.fontSmall }
    }
    component Section: Txt {
        property string words: ""
        text: Theme.head(words)
        Layout.fillWidth: true
        Layout.topMargin: 6
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
        font.bold: true
    }

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: col.implicitHeight
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: col
            width: parent.width
            spacing: 3

            Txt {
                visible: !root.d
                text: "sampling /sys …"
                color: Theme.fgFaint
            }

            // ------------------------------------------------ cpu
            Section {
                visible: !!root.d
                words: root.d ? "CPU // " + root.d.cpu.model : ""
                elide: Text.ElideRight
            }
            Txt {
                visible: !!root.d
                Layout.fillWidth: true
                font.pixelSize: Theme.fontSmall
                color: root.d && root.d.cpu.throttle > 0 ? Theme.amber : Theme.fgFaint
                text: root.d ? "load " + root.d.cpu.load.join(" ")
                    + (root.d.cpu.governor ? "  ·  gov " + root.d.cpu.governor : "")
                    + (root.d.cpu.epp ? "  ·  epp " + root.d.cpu.epp : "")
                    + (root.d.profile ? "  ·  profile " + root.d.profile : "")
                    + (root.d.cpu.throttle > 0 ? "  ·  throttled " + root.d.cpu.throttle + "×" : "") : ""
                elide: Text.ElideRight
            }
            Sparkline {
                visible: !!root.d
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                values: Diag.cpuHist
                maxValue: 1
            }
            GridLayout {
                visible: !!root.d
                Layout.fillWidth: true
                columns: width > 500 ? 2 : 1
                columnSpacing: 14
                rowSpacing: 1
                Repeater {
                    model: root.d ? root.d.cpu.cores : []
                    Meter {
                        required property var modelData
                        Layout.fillWidth: true
                        label: "C" + String(modelData.id).padStart(2, "0")
                        nerdIcon: "󰍛"
                        value: modelData.use
                        tint: modelData.use > 0.9 ? Theme.amber : Theme.fg
                        text: Math.round(modelData.use * 100) + "% " + (modelData.mhz ? (modelData.mhz / 1000).toFixed(1) + "G" : "")
                    }
                }
            }

            // ------------------------------------------------ thermal
            Section {
                visible: !!root.d
                words: "THERMAL" + (Diag.tempHist.length ? "  //  hottest " + Diag.tempHist[Diag.tempHist.length - 1].toFixed(0) + "°C" : "")
            }
            Sparkline {
                visible: !!root.d && Diag.tempHist.length > 1
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                values: Diag.tempHist
                maxValue: 105
                lineColor: Theme.amber
            }
            Txt { visible: !!root.d && root.d.temps.length === 0; text: "no hwmon temperature sensors"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
            Repeater {
                model: root.d ? root.d.temps : []
                Meter {
                    required property var modelData
                    Layout.fillWidth: true
                    label: modelData.chip + " " + modelData.label
                    nerdIcon: "󰔏"
                    value: modelData.c / (modelData.high && modelData.high > 40 ? modelData.high : 100)
                    tint: root.heat(modelData.c, modelData.high)
                    text: modelData.c.toFixed(0) + "°C"
                }
            }

            // ------------------------------------------------ fans
            Section { visible: !!root.d && root.d.fans.length > 0; words: "FANS" }
            Repeater {
                model: root.d ? root.d.fans : []
                Meter {
                    required property var modelData
                    Layout.fillWidth: true
                    label: modelData.chip + " " + modelData.label
                    nerdIcon: "󰈐"
                    value: modelData.rpm / (modelData.max || 6000)
                    text: modelData.rpm + " rpm"
                }
            }

            // ------------------------------------------------ gpu
            Repeater {
                model: root.d ? root.d.gpus : []
                ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 1
                    Section { words: "GPU // " + modelData.vendor + " " + modelData.name + (modelData.state ? "  ·  " + modelData.state : "") }
                    Meter { Layout.fillWidth: true; label: "load"; nerdIcon: "󰢮"; value: modelData.use || 0; text: root.pct(modelData.use) }
                    Meter {
                        visible: modelData.c != null
                        Layout.fillWidth: true
                        label: "temp"
                        nerdIcon: "󰔏"
                        value: (modelData.c || 0) / 100
                        tint: root.heat(modelData.c || 0, 90)
                        text: (modelData.c || 0).toFixed(0) + "°C"
                    }
                    Meter {
                        visible: !!modelData.memTotal
                        Layout.fillWidth: true
                        label: "vram"
                        nerdIcon: "󰘚"
                        value: modelData.memTotal ? modelData.memUsed / modelData.memTotal : 0
                        text: root.gb(modelData.memUsed) + "/" + root.gb(modelData.memTotal)
                    }
                    Txt {
                        visible: modelData.watts != null || modelData.fan != null
                        font.pixelSize: Theme.fontSmall
                        color: Theme.fgFaint
                        text: (modelData.watts != null ? modelData.watts.toFixed(1) + " W" : "") + (modelData.fan != null ? "   fan " + modelData.fan + "%" : "")
                    }
                }
            }
            Sparkline {
                visible: Diag.gpuHist.length > 1
                Layout.fillWidth: true
                Layout.preferredHeight: 24
                values: Diag.gpuHist
                maxValue: 1
            }

            // ------------------------------------------------ battery
            Section {
                visible: !!root.d && !!root.d.battery
                words: root.d && root.d.battery ? "BATTERY // " + root.d.battery.name + (root.d.battery.model ? " " + root.d.battery.model : "") : ""
            }
            Meter {
                visible: !!root.d && !!root.d.battery
                Layout.fillWidth: true
                label: root.d && root.d.battery ? root.d.battery.status.toLowerCase() : ""
                value: root.d && root.d.battery ? (root.d.battery.pct || 0) / 100 : 0
                nerdIcon: root.batteryIcon(value)
                tint: root.d && root.d.battery && root.d.battery.pct <= 15 ? Theme.critical : Theme.fg
                text: root.d && root.d.battery ? Math.round(root.d.battery.pct || 0) + "%" + (root.d.battery.watts ? " " + root.d.battery.watts.toFixed(1) + "W" : "") : ""
            }
            Meter {
                visible: !!root.d && !!root.d.battery && root.d.battery.health != null
                Layout.fillWidth: true
                label: "health"
                nerdIcon: "󰁹"
                value: root.d && root.d.battery ? (root.d.battery.health || 0) : 0
                tint: root.d && root.d.battery && root.d.battery.health < 0.7 ? Theme.amber : Theme.fg
                text: root.d && root.d.battery ? root.pct(root.d.battery.health) + (root.d.battery.cycles ? " · " + root.d.battery.cycles + "cyc" : "") : ""
            }

            // ------------------------------------------------ memory
            Section { visible: !!root.d; words: "MEMORY" }
            Meter {
                visible: !!root.d
                Layout.fillWidth: true
                label: "ram"
                nerdIcon: "󰘚"
                value: root.d ? 1 - root.d.mem.avail / Math.max(1, root.d.mem.total) : 0
                text: root.d ? root.gb(root.d.mem.total - root.d.mem.avail) + "/" + root.gb(root.d.mem.total) : ""
            }
            Meter {
                visible: !!root.d && root.d.mem.swapTotal > 0
                Layout.fillWidth: true
                label: root.d && root.d.mem.zram.length ? "swap (zram)" : "swap"
                nerdIcon: "󰓡"
                value: root.d ? 1 - root.d.mem.swapFree / Math.max(1, root.d.mem.swapTotal) : 0
                text: root.d ? root.gb(root.d.mem.swapTotal - root.d.mem.swapFree) + "/" + root.gb(root.d.mem.swapTotal)
                    + (root.d.mem.zram.length && root.d.mem.zram[0].compr > 0 ? " ×" + (root.d.mem.zram[0].orig / root.d.mem.zram[0].compr).toFixed(1) : "") : ""
            }
        }
    }
}
