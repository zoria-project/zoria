// DiagView.qml — "cyberbrain diagnostics" for the admin panel's DIAGNOSTICS category:
// big DOS-font readouts, LED segment meters and oscilloscope traces (services/Diag.qml).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Item {
    id: root

    readonly property var d: Diag.snapshot
    readonly property var cores: d ? d.cpu.cores : []
    readonly property real cpuAvg: cores.length ? cores.reduce((s, c) => s + c.use, 0) / cores.length : 0
    readonly property real hottest: d ? d.temps.reduce((m, t) => Math.max(m, t.c), 0) : 0
    readonly property int big: width > 1100 ? 44 : 34

    function gb(b) { return b ? (b / 1073741824).toFixed(1) : "—" }
    function heatColor(frac) { return frac >= 0.9 ? Theme.critical : frac >= 0.7 ? Theme.amber : Theme.fg }

    // ---------------------------------------------------------------- building blocks
    // LED meter: lit segments light up in the heat colour of their position
    component Led: Row {
        id: led
        property real value: 0              // 0..1
        property int segments: 24
        property int segW: 7
        property int segH: 14
        property bool ramp: true            // amber/red towards the end
        // (inline components cannot see `root`, so the colour ramp lives here too)
        function heat(f) { return f >= 0.9 ? Theme.critical : f >= 0.7 ? Theme.amber : Theme.fg }
        spacing: 2
        Repeater {
            model: led.segments
            Rectangle {
                required property int index
                readonly property real pos: (index + 1) / led.segments
                readonly property bool lit: pos <= Math.max(0, Math.min(1, led.value)) + 0.0001
                width: led.segW
                height: led.segH
                color: lit ? (led.ramp ? led.heat(pos) : Theme.fg) : Theme.bgRaised
                opacity: lit ? 1 : 0.8
                Behavior on color { ColorAnimation { duration: 180 } }
            }
        }
    }

    // framed module with a title cut into the top edge
    component Module: Rectangle {
        id: mod
        property string title: ""
        property string note: ""
        default property alias body: inner.data
        Layout.fillWidth: true
        implicitHeight: inner.implicitHeight + 34
        color: "transparent"
        border.width: 1
        border.color: Theme.lineDim

        Brackets { z: 5 }
        Rectangle {
            x: 12
            y: -titleText.implicitHeight / 2
            width: titleRow.implicitWidth + 12
            height: titleText.implicitHeight
            color: Theme.bg
            Row {
                id: titleRow
                anchors.centerIn: parent
                spacing: 8
                Text { id: titleText; textFormat: Text.PlainText; text: "[ " + mod.title + " ]"; color: Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: 18 }
                Text { visible: mod.note !== ""; textFormat: Text.PlainText; text: mod.note; color: Theme.fgDim; font.family: Theme.fontDisplay; font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
            }
        }
        ColumnLayout {
            id: inner
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 20
            spacing: 6
        }
    }

    // oscilloscope trace on a phosphor grid
    component Scope: Canvas {
        id: sc
        property var values: []
        property real maxValue: 1
        property color trace: Theme.fg
        Layout.fillWidth: true
        implicitHeight: 70
        onValuesChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.fillStyle = Theme.bg
            ctx.fillRect(0, 0, width, height)
            ctx.strokeStyle = Theme.bgRaised
            ctx.lineWidth = 1
            for (let gx = 0; gx <= 10; gx++) { const x = Math.round(gx * (width - 1) / 10) + 0.5; ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, height); ctx.stroke() }
            for (let gy = 0; gy <= 4; gy++) { const y = Math.round(gy * (height - 1) / 4) + 0.5; ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke() }
            const v = sc.values
            if (!v || v.length < 2) return
            const step = width / (Diag.histLen - 1)
            const x0 = width - (v.length - 1) * step
            // glow, then the trace
            for (const pass of [[4, 0.18], [1.5, 1]]) {
                ctx.strokeStyle = sc.trace
                ctx.globalAlpha = pass[1]
                ctx.lineWidth = pass[0]
                ctx.beginPath()
                for (let i = 0; i < v.length; i++) {
                    const x = x0 + i * step
                    const y = height - 2 - Math.min(1, v[i] / sc.maxValue) * (height - 4)
                    if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
                }
                ctx.stroke()
            }
            ctx.globalAlpha = 1
        }
    }

    component Readout: RowLayout {
        id: ro
        property string label: ""
        property real value: 0
        property string text: ""
        property bool ramp: true
        property int segments: 24
        function heat(f) { return f >= 0.9 ? Theme.critical : f >= 0.7 ? Theme.amber : Theme.fg }
        spacing: 12
        Text { Layout.preferredWidth: 150; textFormat: Text.PlainText; text: ro.label; color: Theme.fgDim; font.family: Theme.fontDisplay; font.pixelSize: 16; elide: Text.ElideRight }
        Led { value: ro.value; segments: ro.segments; ramp: ro.ramp; Layout.alignment: Qt.AlignVCenter }
        Item { Layout.fillWidth: true }
        Text { textFormat: Text.PlainText; text: ro.text; color: ro.ramp ? ro.heat(ro.value) : Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: 20 }
    }

    // ---------------------------------------------------------------- layout
    Rectangle { anchors.fill: parent; color: "transparent"; border.width: 1; border.color: Theme.lineDim }

    Text {
        anchors.centerIn: parent
        visible: !root.d
        text: "CONNECTING TO CYBERBRAIN…"
        color: Theme.fgDim
        font.family: Theme.fontDisplay
        font.pixelSize: 24
        SequentialAnimation on opacity { loops: Animation.Infinite; NumberAnimation { to: 0.3; duration: 600 } NumberAnimation { to: 1; duration: 600 } }
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 14
        visible: !!root.d
        clip: true
        contentHeight: page.implicitHeight + 10
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: page
            width: parent.width
            spacing: 18

            // ------------------------------------------------ header
            RowLayout {
                Layout.fillWidth: true
                spacing: 18
                ColumnLayout {
                    spacing: 0
                    Text { textFormat: Text.PlainText; text: root.d ? root.d.host.toUpperCase() : ""; color: Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: 30 }
                    Text {
                        textFormat: Text.PlainText
                        text: root.d ? root.d.kernel + "  //  UP " + SysMon.fmtUptime(root.d.uptime).toUpperCase() + (root.d.profile ? "  //  " + root.d.profile.toUpperCase() : "") : ""
                        color: Theme.fgDim
                        font.family: Theme.fontDisplay
                        font.pixelSize: 16
                    }
                }
                Item { Layout.fillWidth: true }
                Repeater {
                    model: [
                        { k: "CPU", v: Math.round(root.cpuAvg * 100) + "%", f: root.cpuAvg },
                        { k: "TEMP", v: Math.round(root.hottest) + "°", f: root.hottest / 100 },
                        { k: "RAM", v: root.d ? Math.round((1 - root.d.mem.avail / Math.max(1, root.d.mem.total)) * 100) + "%" : "—", f: root.d ? 1 - root.d.mem.avail / Math.max(1, root.d.mem.total) : 0 }
                    ]
                    ColumnLayout {
                        required property var modelData
                        spacing: -4
                        Text { Layout.alignment: Qt.AlignRight; textFormat: Text.PlainText; text: modelData.k; color: Theme.fgDim; font.family: Theme.fontDisplay; font.pixelSize: 14 }
                        Text { Layout.alignment: Qt.AlignRight; textFormat: Text.PlainText; text: modelData.v; color: root.heatColor(modelData.f); font.family: Theme.fontDisplay; font.pixelSize: root.big }
                    }
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: page.width > 1000 ? 2 : 1
                columnSpacing: 18
                rowSpacing: 22

                // ------------------------------------------------ cpu
                Module {
                    Layout.alignment: Qt.AlignTop
                    title: "CPU"
                    note: root.d ? root.d.cpu.model : ""
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: root.d ? "LOAD " + root.d.cpu.load.join(" ") + (root.d.cpu.governor ? "   GOV " + root.d.cpu.governor.toUpperCase() : "")
                            + (root.d.cpu.throttle > 0 ? "   THROTTLED ×" + root.d.cpu.throttle : "") : ""
                        color: root.d && root.d.cpu.throttle > 0 ? Theme.amber : Theme.fgDim
                        font.family: Theme.fontDisplay
                        font.pixelSize: 15
                        elide: Text.ElideRight
                    }
                    Scope { values: Diag.cpuHist; maxValue: 1 }
                    // per-core columns, like a spectrum analyser
                    Item {
                        Layout.fillWidth: true
                        implicitHeight: 118
                        Row {
                            id: coreRow
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            spacing: Math.max(2, Math.min(10, (parent.width - root.cores.length * 12) / Math.max(1, root.cores.length)))
                            Repeater {
                                model: root.cores
                                Column {
                                    required property var modelData
                                    spacing: 3
                                    Column {
                                        spacing: 2
                                        Repeater {
                                            model: 10
                                            Rectangle {
                                                required property int index
                                                readonly property real pos: (10 - index) / 10
                                                width: Math.max(8, Math.min(22, (coreRow.parent.width - 20) / Math.max(1, root.cores.length) - coreRow.spacing))
                                                height: 7
                                                color: pos <= modelData.use + 0.05 ? root.heatColor(pos) : Theme.bgRaised
                                            }
                                        }
                                    }
                                    Text {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        textFormat: Text.PlainText
                                        text: String(modelData.id).padStart(2, "0")
                                        color: Theme.fgFaint
                                        font.family: Theme.fontDisplay
                                        font.pixelSize: 11
                                    }
                                }
                            }
                        }
                    }
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        Layout.fillWidth: true
                        visible: root.cores.length > 0 && !!root.cores[0].mhz
                        textFormat: Text.PlainText
                        text: "FREQ " + (root.cores.length ? (Math.min(...root.cores.map(c => c.mhz || 0)) / 1000).toFixed(1) + "–" + (Math.max(...root.cores.map(c => c.mhz || 0)) / 1000).toFixed(1) + " GHz" : "")
                        color: Theme.fgDim
                        font.family: Theme.fontDisplay
                        font.pixelSize: 15
                    }
                }

                // ------------------------------------------------ thermal
                Module {
                    Layout.alignment: Qt.AlignTop
                    title: "THERMAL"
                    note: "PEAK " + Math.round(root.hottest) + "°C"
                    Scope { values: Diag.tempHist; maxValue: 105; trace: Theme.amber }
                    Text { visible: !!root.d && root.d.temps.length === 0; text: "NO HWMON SENSORS"; color: Theme.fgFaint; font.family: Theme.fontDisplay; font.pixelSize: 16 }
                    Repeater {
                        model: root.d ? root.d.temps : []
                        Readout {
                            required property var modelData
                            Layout.fillWidth: true
                            label: (modelData.chip + " " + modelData.label).toUpperCase()
                            value: modelData.c / (modelData.high && modelData.high > 40 ? modelData.high : 100)
                            text: modelData.c.toFixed(0) + "°C"
                            segments: 20
                        }
                    }
                    Repeater {
                        model: root.d ? root.d.fans : []
                        Readout {
                            required property var modelData
                            Layout.fillWidth: true
                            label: (modelData.label).toUpperCase()
                            value: modelData.rpm / (modelData.max || 6000)
                            text: modelData.rpm + " RPM"
                            ramp: false
                            segments: 20
                        }
                    }
                }

                // ------------------------------------------------ gpu
                Repeater {
                    model: root.d ? root.d.gpus : []
                    Module {
                        required property var modelData
                        Layout.alignment: Qt.AlignTop
                        title: "GPU"
                        note: (modelData.vendor + " " + modelData.name + (modelData.state ? " · " + modelData.state : "")).toUpperCase()
                        Readout { Layout.fillWidth: true; label: "LOAD"; value: modelData.use || 0; text: Math.round((modelData.use || 0) * 100) + "%" }
                        Readout { visible: modelData.c !== null; Layout.fillWidth: true; label: "CORE"; value: (modelData.c || 0) / 100; text: Math.round(modelData.c || 0) + "°C" }
                        Readout {
                            visible: !!modelData.memTotal
                            Layout.fillWidth: true
                            label: "VRAM"
                            value: modelData.memTotal ? modelData.memUsed / modelData.memTotal : 0
                            text: root.gb(modelData.memUsed) + "/" + root.gb(modelData.memTotal) + "G"
                            ramp: false
                        }
                        Text {
                            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                            visible: modelData.watts !== null || modelData.fan !== null
                            textFormat: Text.PlainText
                            text: (modelData.watts !== null ? modelData.watts.toFixed(1) + " W" : "") + (modelData.fan !== null ? "   FAN " + modelData.fan + "%" : "")
                            color: Theme.fgDim
                            font.family: Theme.fontDisplay
                            font.pixelSize: 16
                        }
                    }
                }

                // ------------------------------------------------ power
                Module {
                    visible: !!root.d && !!root.d.battery
                    Layout.alignment: Qt.AlignTop
                    title: "POWER CELL"
                    note: root.d && root.d.battery ? (root.d.battery.status || "").toUpperCase() : ""
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 18
                        Text {
                            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                            textFormat: Text.PlainText
                            text: root.d && root.d.battery ? Math.round(root.d.battery.pct || 0) + "%" : ""
                            color: root.d && root.d.battery && root.d.battery.pct <= 15 ? Theme.critical : Theme.fg
                            font.family: Theme.fontDisplay
                            font.pixelSize: root.big
                        }
                        ColumnLayout {
                            spacing: 2
                            Text { textFormat: Text.PlainText; text: root.d && root.d.battery && root.d.battery.watts ? root.d.battery.watts.toFixed(1) + " W DRAW" : ""; color: Theme.fgDim; font.family: Theme.fontDisplay; font.pixelSize: 16 }
                            Text {
                                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                                textFormat: Text.PlainText
                                text: root.d && root.d.battery && root.d.battery.health !== null ? "HEALTH " + Math.round(root.d.battery.health * 100) + "%" + (root.d.battery.cycles ? "  ·  " + root.d.battery.cycles + " CYCLES" : "") : ""
                                color: root.d && root.d.battery && root.d.battery.health < 0.7 ? Theme.amber : Theme.fgDim
                                font.family: Theme.fontDisplay
                                font.pixelSize: 16
                            }
                        }
                    }
                    Led { value: root.d && root.d.battery ? (root.d.battery.pct || 0) / 100 : 0; segments: 32; segW: 9; segH: 18; ramp: false }
                }

                // ------------------------------------------------ memory
                Module {
                    Layout.alignment: Qt.AlignTop
                    title: "MEMORY"
                    note: root.d ? root.gb(root.d.mem.total) + "G INSTALLED" : ""
                    Readout {
                        Layout.fillWidth: true
                        label: "RAM"
                        value: root.d ? 1 - root.d.mem.avail / Math.max(1, root.d.mem.total) : 0
                        text: root.d ? root.gb(root.d.mem.total - root.d.mem.avail) + "G" : ""
                    }
                    Readout {
                        visible: !!root.d && root.d.mem.swapTotal > 0
                        Layout.fillWidth: true
                        label: root.d && root.d.mem.zram.length ? "SWAP · ZRAM" : "SWAP"
                        value: root.d ? 1 - root.d.mem.swapFree / Math.max(1, root.d.mem.swapTotal) : 0
                        text: root.d ? root.gb(root.d.mem.swapTotal - root.d.mem.swapFree) + "G" : ""
                    }
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        visible: !!root.d && root.d.mem.zram.length > 0 && root.d.mem.zram[0].compr > 0
                        textFormat: Text.PlainText
                        text: root.d && root.d.mem.zram.length && root.d.mem.zram[0].compr > 0 ? "ZRAM RATIO ×" + (root.d.mem.zram[0].orig / root.d.mem.zram[0].compr).toFixed(1) : ""
                        color: Theme.fgDim
                        font.family: Theme.fontDisplay
                        font.pixelSize: 16
                    }
                }
            }
        }
    }
}
