// ControlPrefs.qml — CONTROL as a Preferences window (PRESETS 12.8): a row of icon buttons across the top chooses the pane below.
// Sliders are bevelled with a slab knob, toggles are bevelled buttons that stay pressed while on. Panes: Network, Sound, Display,
// Power, Session. It replaces the panel layout of Sidebar.qml while the `prefsPanes` knob is on. Esc or the close button ends it.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; left: true; right: true; bottom: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Ui.sidebar && Config.prefsPanes
    WlrLayershell.namespace: "zoria-prefs"         // full screen: not blurred whole on Wayfire
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.OnDemand
    mask: Region { item: win }

    readonly property int pane: Ui.prefsPane
    readonly property var panes: [{ t: "Network" }, { t: "Sound" }, { t: "Display" }, { t: "Power" }, { t: "Session" }]

    // a bevelled slider: the track is a sunken slab, the knob a raised one
    component SlabSlider: Item {
        id: sl
        property real value: 0
        property string caption: ""
        signal moved(real v)
        width: parent ? parent.width : 300; height: 40
        Text { x: 0; y: 0; textFormat: Text.PlainText; text: sl.caption + "  " + Math.round(sl.value * 100) + "%"; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
        Rectangle { id: track; x: 0; y: 20; width: parent.width; height: 14; color: Theme.bgAlt; border.width: 1; border.color: Theme.lightInk ? Theme.line : "#000000" }
        Rectangle {
            x: Math.round((track.width - width) * Math.max(0, Math.min(1, sl.value))); y: 17; width: 22; height: 20
            color: Theme.bgRaised; border.width: 2; border.color: Theme.lightInk ? Theme.line : "#000000"
        }
        MouseArea {
            anchors.fill: parent
            function set(mx) { sl.moved(Math.max(0, Math.min(1, (mx - 11) / Math.max(1, track.width - 22)))) }
            onPressed: ev => set(ev.x)
            onPositionChanged: ev => { if (pressed) set(ev.x) }
        }
    }

    Box {
        id: win
        ceremonial: true
        width: 520; height: 330
        x: Math.round((parent.width - width) / 2)
        y: Math.round(Math.max(48, (parent.height - height) / 3))
        focus: true
        Keys.onEscapePressed: Ui.closeSidebar()

        Text { x: 14; y: 8; text: "Preferences"; color: Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontLarge; font.bold: true }
        Btn { x: parent.width - width - 10; y: 6; label: "Close ×"; onClicked: Ui.closeSidebar() }

        // the row of pane buttons
        Row {
            id: icons
            x: 14; y: 40; spacing: 8
            Repeater {
                model: root.panes
                Rectangle {
                    id: tile
                    required property var modelData
                    required property int index
                    readonly property bool on: root.pane === index
                    width: 86; height: 64
                    color: on ? Qt.darker(Theme.bgRaised, 1.12) : Theme.bgRaised
                    border.width: 2; border.color: Theme.lightInk ? Theme.line : "#000000"
                    Rectangle {                                        // a small drawn glyph per pane, in the ink colour
                        anchors.horizontalCenter: parent.horizontalCenter; y: 8; width: 28; height: 24; color: "transparent"
                        Rectangle { visible: tile.index === 0; anchors.fill: parent; color: "transparent"; border.width: 2; border.color: Theme.fg
                                    Rectangle { anchors.centerIn: parent; width: 10; height: 10; radius: 5; color: Theme.fg } }
                        Row { visible: tile.index === 1; anchors.centerIn: parent; spacing: 3
                              Repeater { model: 4; Rectangle { required property int index; width: 4; height: 6 + index * 5; anchors.bottom: parent.bottom; color: Theme.fg } } }
                        Rectangle { visible: tile.index === 2; anchors.fill: parent; color: "transparent"; border.width: 2; border.color: Theme.fg
                                    Rectangle { anchors.centerIn: parent; width: 8; height: 8; color: Theme.fg } }
                        Rectangle { visible: tile.index === 3; anchors.centerIn: parent; width: 14; height: 22; color: "transparent"; border.width: 2; border.color: Theme.fg
                                    Rectangle { anchors.bottom: parent.bottom; anchors.margins: 3; anchors.horizontalCenter: parent.horizontalCenter; width: 6; height: 9; color: Theme.fg } }
                        Rectangle { visible: tile.index === 4; anchors.centerIn: parent; width: 22; height: 22; radius: 11; color: "transparent"; border.width: 2; border.color: Theme.fg
                                    Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: 2; height: 10; color: Theme.fg } }
                    }
                    Text { anchors.horizontalCenter: parent.horizontalCenter; y: 40; textFormat: Text.PlainText; text: tile.modelData.t; color: Theme.fg
                           font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: tile.on }
                    MouseArea { anchors.fill: parent; onClicked: Ui.prefsPane = tile.index }
                }
            }
        }
        // the pane
        Rectangle {
            x: 14; y: 112; width: parent.width - 28; height: parent.height - 126
            color: Theme.bgAlt; border.width: 2; border.color: Theme.lightInk ? Theme.line : "#000000"
            Column {
                anchors.fill: parent; anchors.margins: 14; spacing: 12
                // --- Network
                Column { visible: root.pane === 0; width: parent.width; spacing: 10
                    Text { textFormat: Text.PlainText; text: (Net.online ? "Connected" : "Not connected") + (Net.type ? " · " + Net.type : ""); color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
                    Row { spacing: 8
                        Btn { label: "Wi-Fi"; active: Net.wifiEnabled; onClicked: Net.setWifi(!Net.wifiEnabled) }
                        Btn { visible: Bt.available; label: "Bluetooth"; active: Bt.enabled; onClicked: { Bt.toggle() } } }
                }
                // --- Sound
                Column { visible: root.pane === 1; width: parent.width; spacing: 10
                    SlabSlider { caption: "Output volume"; value: Audio.volume; onMoved: v => Audio.setVolume(v) }
                    Row { spacing: 8
                        Btn { label: "Speaker mute"; active: Audio.muted; onClicked: { Audio.toggleMute() } }
                        Btn { visible: Audio.micReady; label: "Microphone mute"; active: Audio.micMuted; onClicked: { Audio.toggleMic() } } }
                }
                // --- Display
                Column { visible: root.pane === 2; width: parent.width; spacing: 10
                    SlabSlider { visible: Display.brightnessAvailable; caption: "Brightness"; value: Display.brightness; onMoved: v => Display.setBrightness(v) }
                    Text { visible: !Display.brightnessAvailable; text: "Brightness cannot be set on this display"; color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
                    Btn { label: "Night light"; active: Display.night; onClicked: { Display.toggleNight() } }
                }
                // --- Power
                Column { visible: root.pane === 3; width: parent.width; spacing: 10
                    Loader { width: parent.width; source: "PowerModes.qml" }
                    Btn { label: "No sleep"; active: SleepLock.active; onClicked: { SleepLock.toggle() } }
                }
                // --- Session
                Row { visible: root.pane === 4; spacing: 8
                    Btn { label: "Lock"; onClicked: Compositor.lock() }
                    Btn { label: "Suspend"; confirm: true; onClicked: Quickshell.execDetached(["systemctl", "suspend"]) }
                    Btn { label: "Log off"; confirm: true; danger: true; onClicked: Compositor.logout() }
                    Btn { label: "Restart"; confirm: true; danger: true; onClicked: Quickshell.execDetached(["systemctl", "reboot"]) }
                    Btn { label: "Power off"; confirm: true; danger: true; onClicked: Quickshell.execDetached(["systemctl", "poweroff"]) }
                }
            }
        }
    }
}
