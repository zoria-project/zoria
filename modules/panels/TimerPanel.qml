// TimerPanel.qml — stopwatch with laps and countdowns (services/Timers.qml).
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "timer"
    defaultWidth: 460
    defaultHeight: 560
    minWidth: 380
    minHeight: 320
    subtitle: Timers.running.length > 0 ? Timers.running.length + " running" + (Config.timerKeepAwake ? " · awake" : "") : "space start · L lap · R reset"

    component Input: Rectangle {
        id: box
        property alias text: field.text
        property alias input: field
        property string placeholder: ""
        signal accepted()
        implicitHeight: 28
        color: Theme.bgAlt
        border.width: 1
        border.color: field.activeFocus ? Theme.line : Theme.lineDim
        TextInput {
            id: field
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            verticalAlignment: TextInput.AlignVCenter
            color: Theme.fg
            selectionColor: Theme.fg
            selectedTextColor: Theme.bg
            font.family: Theme.font
            font.pixelSize: Theme.fontNormal
            clip: true
            onAccepted: box.accepted()
            Txt { visible: parent.text === ""; text: box.placeholder; color: Theme.fgFaint; height: parent.height }
        }
    }

    function addFromInputs() {
        const t = Timers.addText(durInput.text, labelInput.text.trim())
        if (t) { durInput.text = ""; labelInput.text = "" }
        else durInput.input.forceActiveFocus()
    }

    Item {
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            if (durInput.input.activeFocus || labelInput.input.activeFocus) return
            if (ev.key === Qt.Key_Space) Timers.swToggle()
            else if (ev.key === Qt.Key_L) Timers.swLap()
            else if (ev.key === Qt.Key_R) Timers.swReset()
            else return
            ev.accepted = true
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: Theme.gap

            // ------------------------------------------------ stopwatch
            Txt { text: Theme.say("STOPWATCH"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
            Txt {
                Layout.alignment: Qt.AlignHCenter
                text: Timers.fmt(Timers.swElapsed, true)
                font.family: Theme.fontDisplay
                font.pixelSize: 46
                color: Timers.swRunning ? Theme.fg : Theme.fgDim
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 6
                Btn { label: Timers.swRunning ? "STOP" : (Timers.swElapsed > 0 ? "RESUME" : "START"); active: Timers.swRunning; onClicked: Timers.swToggle() }
                Btn { label: "LAP"; enabled: Timers.swRunning; onClicked: Timers.swLap() }
                Btn { label: "RESET"; enabled: Timers.swElapsed > 0; onClicked: Timers.swReset() }
            }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(96, contentHeight)
                visible: Timers.laps.length > 0
                clip: true
                model: Timers.laps
                delegate: Txt {
                    required property var modelData
                    width: ListView.view.width
                    font.pixelSize: Theme.fontSmall
                    color: Theme.fgDim
                    text: Theme.say("LAP ") + String(modelData.n).padStart(2, "0") + "    +" + Timers.fmt(modelData.split, true) + "    " + Timers.fmt(modelData.total, true)
                }
            }

            Separator { Layout.fillWidth: true }

            // ------------------------------------------------ countdowns
            RowLayout {
                Layout.fillWidth: true
                Txt { Layout.fillWidth: true; text: Theme.say("COUNTDOWN"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                Btn { visible: Timers.timers.some(t => t.done); label: "CLEAR DONE"; flat: true; fontSize: 10; onClicked: Timers.clearDone() }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Input { id: durInput; Layout.preferredWidth: 130; placeholder: "25m · 1h30 · 12:30"; onAccepted: root.addFromInputs() }
                Input { id: labelInput; Layout.fillWidth: true; placeholder: "label (optional)"; onAccepted: root.addFromInputs() }
                Btn { label: "ADD"; onClicked: root.addFromInputs() }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: [["1m", "1 min"], ["5m", "5 min"], ["10m", "10 min"], ["25m", "pomodoro"], ["5m", "break"], ["45m", "45 min"], ["1h", "1 h"]]
                    Btn {
                        required property var modelData
                        label: modelData[1].toUpperCase()
                        flat: false
                        fontSize: 10
                        onClicked: Timers.addText(modelData[0], modelData[1])
                    }
                }
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 4
                model: Timers.timers
                boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    readonly property real remainingMs: Timers.remaining(modelData)
                    width: ListView.view.width
                    height: 54
                    color: modelData.done ? "transparent" : Theme.bgAlt
                    border.width: 1
                    border.color: modelData.done ? Theme.amber : Theme.lineDim

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 10
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Txt {
                                Layout.fillWidth: true
                                text: row.modelData.label + (row.modelData.paused ? "  (paused)" : "")
                                color: Theme.fgDim
                                font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                            }
                            AsciiBar {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                clip: true
                                value: 1 - row.remainingMs / Math.max(1, row.modelData.duration)
                                nerdIcon: "󰔛"
                                cells: Math.max(6, Math.floor(width / 6.8) - 2)
                                color: row.modelData.done ? Theme.amber : Theme.fg
                            }
                        }
                        Txt {
                            text: row.modelData.done ? "DONE" : Timers.fmt(row.remainingMs)
                            font.family: Theme.fontDisplay
                            font.pixelSize: 24
                            color: row.modelData.done ? Theme.amber : Theme.fg
                            SequentialAnimation on opacity {
                                running: !!row.modelData.done && Theme.anim > 0
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.3; duration: 500 }
                                NumberAnimation { to: 1; duration: 500 }
                            }
                        }
                        Column {
                            spacing: 3
                            Row {
                                spacing: 3
                                Btn { visible: !row.modelData.done; label: row.modelData.paused ? "▶" : "Ⅱ"; fontSize: 10; onClicked: Timers.pause(row.modelData) }
                                Btn { label: "+1M"; fontSize: 10; onClicked: Timers.plus(row.modelData, 60000) }
                            }
                            Row {
                                spacing: 3
                                Btn { label: "↺"; fontSize: 10; onClicked: Timers.restart(row.modelData) }
                                Btn { label: "×"; fontSize: 10; danger: true; onClicked: Timers.remove(row.modelData) }
                            }
                        }
                    }
                }
                Txt {
                    anchors.centerIn: parent
                    visible: parent.count === 0
                    text: "-- no countdowns --"
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
    }
}
