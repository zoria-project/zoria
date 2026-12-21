// SoundSettings.qml — the Sound page: the volume of the default output and input, which device is the default, and the
// volume of each application that is playing. The switch beside a volume turns the sound on and off (mute).
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 6
    Timer { interval: 3000; repeat: true; triggeredOnStart: true; running: root.visible; onTriggered: Audio.refreshApps() }

    Txt { leftPadding: 2; text: "Volume"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        width: parent.width
        SettingAction {
            title: "Output"
            note: Audio.sink ? Audio.label(Audio.sink) : "No output device"
            SettingSlider { percent: true; from: 0; to: 1; stepSize: 0.01; value: Audio.volume; onMoved: v => Audio.setVolume(v) }
            SettingSwitch { checked: !Audio.muted; Accessible.name: "Output sound on"; onToggled: Audio.toggleMute() }
        }
        SettingAction {
            separator: true
            title: "Microphone"
            note: Audio.source ? Audio.label(Audio.source) : "No input device"
            SettingSlider { percent: true; from: 0; to: 1; stepSize: 0.01; value: Audio.micVolume; onMoved: v => Audio.setMicVolume(v) }
            SettingSwitch { checked: !Audio.micMuted; Accessible.name: "Microphone on"; onToggled: Audio.toggleMic() }
        }
    }

    Txt { visible: Audio.sinks.length > 0; leftPadding: 2; topPadding: 6; text: "Output device"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        visible: Audio.sinks.length > 0
        width: parent.width
        Repeater {
            model: Audio.sinks
            SettingAction {
                required property var modelData
                required property int index
                separator: index > 0
                title: Audio.label(modelData)
                Btn {
                    label: modelData === Audio.sink ? "Default" : "Use"
                    active: modelData === Audio.sink
                    onClicked: Audio.setDefaultSink(modelData)
                }
            }
        }
    }

    Txt { visible: Audio.sources.length > 0; leftPadding: 2; topPadding: 6; text: "Input device"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        visible: Audio.sources.length > 0
        width: parent.width
        Repeater {
            model: Audio.sources
            SettingAction {
                required property var modelData
                required property int index
                separator: index > 0
                title: Audio.label(modelData)
                Btn {
                    label: modelData === Audio.source ? "Default" : "Use"
                    active: modelData === Audio.source
                    onClicked: Audio.setDefaultSource(modelData)
                }
            }
        }
    }

    Txt { visible: Audio.streams.length > 0; leftPadding: 2; topPadding: 6; text: "Applications"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        visible: Audio.streams.length > 0
        width: parent.width
        Repeater {
            model: Audio.streams
            SettingAction {
                id: stream
                required property var modelData
                required property int index
                readonly property bool muted: modelData.audio ? modelData.audio.muted : false
                separator: index > 0
                title: Audio.label(modelData)
                SettingSlider {
                    percent: true; from: 0; to: 1; stepSize: 0.01
                    value: stream.modelData.audio ? stream.modelData.audio.volume : 0
                    onMoved: v => Audio.setNodeVolume(stream.modelData, v)
                }
                SettingSwitch {
                    checked: !stream.muted
                    onToggled: if (stream.modelData.audio) stream.modelData.audio.muted = !stream.modelData.audio.muted
                }
            }
        }
    }

    // running applications that are not playing now: their volume is kept and put on their sound when they play
    Txt { visible: Audio.knownApps.length > 0; leftPadding: 2; topPadding: 6; text: "Running, not playing"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        visible: Audio.knownApps.length > 0
        width: parent.width
        Repeater {
            model: Audio.knownApps
            SettingAction {
                id: idle
                required property string modelData
                required property int index
                separator: index > 0
                title: Audio.appLabel(modelData)
                SettingSlider {
                    percent: true; from: 0; to: 1; stepSize: 0.01
                    accessibleLabel: "Volume of " + idle.title
                    value: { Config.audioAppVolumes; Audio.wpVolumes; Audio.pendingVolumes; return Audio.appVolume(idle.modelData) }
                    onMoved: v => Audio.setAppVolume(idle.modelData, v)
                }
            }
        }
    }
}
