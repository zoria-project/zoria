// DisplaySettings.qml — the Displays page: every output with its mode, scale, rotation and position, then brightness and
// night light. Output changes are drafted and applied together (revish-helper displays); after Apply the previous
// setup comes back by itself unless it is kept within 20 seconds.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import qs.config
import qs.services
import qs.components
import "settingsPages.js" as Pages

Column {
    id: root
    spacing: 6
    property var outputs: []
    property var draft: []
    property var pending: null
    property string status: ""
    property int modesOpen: -1                     // the output whose list of modes is showing
    readonly property var rotations: ["none", "left", "right", "inverted"]
    function request(action, value) {
        if (process.running) return
        process.command = [Quickshell.shellPath("bin/revish-helper"), "displays", action]
            .concat(value === undefined ? [] : [typeof value === "string" ? value : JSON.stringify(value)])
        process.running = true
    }
    function edit(index, key, value) {
        const next = draft.slice()
        next[index] = Object.assign({}, next[index])
        next[index][key] = value
        draft = next
    }

    component Coordinate: Rectangle {
        id: box
        property int value: 0
        signal edited(int value)
        implicitWidth: 70
        implicitHeight: 26
        radius: Math.min(Theme.radius, 4)
        color: Theme.bg
        border.width: 1
        border.color: input.activeFocus ? Theme.accent : Theme.lineDim
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            horizontalAlignment: TextInput.AlignRight
            verticalAlignment: TextInput.AlignVCenter
            color: Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            selectByMouse: true
            validator: IntValidator { bottom: -32768; top: 32768 }
            text: String(box.value)
            onEditingFinished: { box.edited(parseInt(text) || 0); text = Qt.binding(() => String(box.value)) }
        }
    }

    Txt { leftPadding: 2; text: "Shell interface scale"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        width: parent.width
        SettingAction {
            title: "Interface scale"
            note: "Scales the bar, dock, launcher, panels and text independently of display resolution"
            SettingSlider {
                from: 75; to: 200; stepSize: 5; unit: "%"
                value: Config.uiScale
                onMoved: v => Settings.setConfig("uiScale", v)
            }
        }
        SettingAction {
            separator: true
            title: "Quick sizes"
            Repeater {
                model: [100, 115, 125, 150, 175, 200]
                Btn {
                    required property int modelData
                    label: modelData + "%"
                    active: Config.uiScale === modelData
                    onClicked: Settings.setConfig("uiScale", modelData)
                }
            }
        }
        SettingAction {
            separator: true
            title: "Window frame scale"
            note: "Scales window title bars, frame buttons and borders independently"
            SettingSlider {
                from: 75; to: 200; stepSize: 5; unit: "%"
                value: Config.frameScale
                onMoved: v => Settings.setConfig("frameScale", v)
            }
        }
        SettingAction {
            separator: true
            title: "Quick frame sizes"
            Repeater {
                model: [100, 115, 125, 150, 175, 200]
                Btn {
                    required property int modelData
                    label: modelData + "%"
                    active: Config.frameScale === modelData
                    onClicked: Settings.setConfig("frameScale", modelData)
                }
            }
        }
    }

    Txt { width: parent.width; text: root.status; visible: text !== ""; wrapMode: Text.WordWrap; color: Theme.amber; font.pixelSize: Theme.fontSmall }

    Repeater {
        model: root.outputs
        Column {
            id: output
            required property var modelData
            required property int index
            readonly property var d: root.draft[index] || ({})
            readonly property var mode: modelData.modes.find(m => String(m.id) === String(d.mode))
            width: root.width
            spacing: 6
            enabled: !root.pending && !process.running

            Txt { leftPadding: 2; topPadding: output.index > 0 ? 6 : 0; text: output.modelData.name; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
            SettingCard {
                width: parent.width
                SettingAction {
                    title: "Enabled"
                    SettingSwitch { checked: !!output.d.enabled; onToggled: root.edit(output.index, "enabled", !output.d.enabled) }
                }
                SettingAction {
                    separator: true
                    title: "Resolution and refresh rate"
                    SettingCombo {
                        text: output.mode ? output.mode.name : "—"
                        open: root.modesOpen === output.index
                        onToggled: root.modesOpen = root.modesOpen === output.index ? -1 : output.index
                    }
                }
                Flow {
                    visible: root.modesOpen === output.index
                    x: 14
                    width: parent.width - 28
                    spacing: 4
                    bottomPadding: 12
                    Repeater {
                        model: root.modesOpen === output.index ? output.modelData.modes : []
                        Btn {
                            required property var modelData
                            label: modelData.name
                            active: String(modelData.id) === String(output.d.mode)
                            onClicked: { root.edit(output.index, "mode", String(modelData.id)); root.modesOpen = -1 }
                        }
                    }
                }
                SettingAction {
                    separator: true
                    title: "Scale"
                    SettingSlider {
                        from: 50; to: 400; stepSize: 5; unit: "%"
                        value: Math.round((output.d.scale || 1) * 100)
                        onMoved: v => root.edit(output.index, "scale", v / 100)
                    }
                }
                SettingAction {
                    separator: true
                    title: "Common display scales"
                    Repeater {
                        model: [100, 125, 150, 175, 200]
                        Btn {
                            required property int modelData
                            label: modelData + "%"
                            active: Math.round((output.d.scale || 1) * 100) === modelData
                            onClicked: root.edit(output.index, "scale", modelData / 100)
                        }
                    }
                }
                SettingAction {
                    separator: true
                    title: "Rotation"
                    Repeater {
                        model: root.rotations
                        Btn {
                            required property string modelData
                            label: modelData === "inverted" ? "Upside down" : Pages.sentence(modelData)
                            active: (output.d.rotation || "none") === modelData
                            onClicked: root.edit(output.index, "rotation", modelData)
                        }
                    }
                }
                SettingAction {
                    separator: true
                    title: "Position"
                    note: "Top left corner, in logical pixels"
                    Txt { text: "X"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                    Coordinate { value: output.d.x || 0; onEdited: v => root.edit(output.index, "x", v) }
                    Txt { text: "Y"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                    Coordinate { value: output.d.y || 0; onEdited: v => root.edit(output.index, "y", v) }
                }
            }
        }
    }

    SettingCard {
        width: parent.width
        visible: root.outputs.length > 0 || !!root.pending
        SettingAction {
            title: root.pending ? "Keep these display settings?" : "Apply the changes"
            note: root.pending ? "Confirm within 20 seconds. Otherwise the previous display setup is restored automatically."
                : "Nothing above changes the screens until you apply it"
            noteColor: root.pending ? Theme.amber : Theme.fgDim
            Btn { label: "Refresh"; visible: !root.pending; enabled: !process.running; onClicked: root.request("read") }
            Btn { label: "Apply"; visible: !root.pending; active: true; enabled: !process.running && root.outputs.length > 0; onClicked: root.request("apply", root.draft) }
            Btn { label: "Revert"; visible: !!root.pending; onClicked: root.request("revert", root.pending.token) }
            Btn { label: "Keep changes"; visible: !!root.pending; active: true; onClicked: root.request("confirm", root.pending.token) }
        }
    }

    Txt { leftPadding: 2; topPadding: 6; text: "Brightness and night light"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        width: parent.width
        SettingAction {
            visible: Display.brightnessAvailable
            title: "Brightness"
            SettingSlider { percent: true; from: 0; to: 1; stepSize: 0.01; value: Display.brightness; onMoved: v => Display.setBrightness(v) }
        }
        SettingAction {
            separator: Display.brightnessAvailable
            title: "Night light"
            note: "Warmer colours, easier on the eyes in the evening"
            SettingSwitch { checked: Display.night; onToggled: Display.toggleNight() }
        }
    }

    Process {
        id: process
        stdout: StdioCollector {
            onStreamFinished: {
                if (!text.trim()) return
                try {
                    const data = JSON.parse(text)
                    root.outputs = data.outputs
                    root.pending = data.pending
                    const rotations = {1: "none", 2: "left", 4: "inverted", 8: "right", 16: "flipped", 32: "flipped90", 64: "flipped180", 128: "flipped270"}
                    root.draft = data.outputs.map(o => ({name: o.name, enabled: o.enabled, mode: o.currentModeId, scale: o.scale, x: o.pos.x, y: o.pos.y, rotation: rotations[o.rotation] || "none"}))
                    root.status = ""
                } catch (e) { root.status = "Could not read displays: " + e }
            }
        }
        stderr: StdioCollector { onStreamFinished: if (text.trim()) root.status = text.trim() }
    }
    Timer { interval: 1000; repeat: true; running: !!root.pending; onTriggered: if (Date.now() / 1000 > root.pending.deadline + 1) root.request("read") }
    Component.onCompleted: request("read")
}
