// Display.qml — screen brightness and KWin Night Color (scripts/display.sh).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property real brightness: 0        // 0..1
    property bool brightnessAvailable: false
    property bool night: false

    function script(args) { return ["sh", Quickshell.shellPath("scripts/display.sh")].concat(args) }

    function setBrightness(v) {
        const pct = Math.round(Math.max(0.01, Math.min(1, v)) * 100)
        brightness = pct / 100
        setter.command = script(["set-brightness", String(pct)])
        if (!setter.running) setter.running = true
        else pending.restart()
    }
    function toggleNight() {
        night = !night
        Quickshell.execDetached(script(night ? ["night-on", String(Config.nightTemperature)] : ["night-off"]))
    }

    Process { id: setter }
    Timer { id: pending; interval: 80; onTriggered: if (!setter.running) setter.running = true; else restart() }

    // sysfs backlight: read directly (no process per poll); the script is only the fallback
    property string backlight: ""      // e.g. /sys/class/backlight/nvidia_wmi_ec_backlight
    property real sysMax: 0
    Process {
        id: findBacklight
        running: true
        command: ["sh", "-c", "for d in /sys/class/backlight/*; do [ -r \"$d/brightness\" ] && { echo \"$d\"; cat \"$d/max_brightness\"; break; }; done"]
        stdout: StdioCollector {
            onStreamFinished: {
                const l = text.trim().split("\n")
                if (l.length === 2 && Number(l[1]) > 0) { root.sysMax = Number(l[1]); root.backlight = l[0] }
            }
        }
    }
    FileView {
        id: sysBrightness
        path: root.backlight ? root.backlight + "/brightness" : ""
        printErrors: false
        onLoaded: {
            const v = Number(text().trim())
            if (root.sysMax > 0 && !isNaN(v)) {
                root.brightnessAvailable = true
                if (!setter.running && !pending.running) root.brightness = v / root.sysMax
            }
        }
    }

    Process {
        id: getter
        command: root.script(["brightness"])
        stdout: StdioCollector {
            onStreamFinished: {
                const p = text.trim().split(/\s+/).map(Number)
                root.brightnessAvailable = p[1] > 0
                if (p[1] > 0 && !setter.running) root.brightness = p[0] / p[1]
            }
        }
    }
    Process {
        id: nightProc
        command: root.script(["night"])
        stdout: StdioCollector { onStreamFinished: root.night = text.trim() === "true" }
    }

    // sysfs is a file read (cheap); without a backlight each read starts processes, so a screen whose brightness cannot be
    // read is asked again only once a minute (an external monitor that gains a backend later is still found)
    Timer {
        interval: root.backlight ? (Ui.sidebar ? 400 : 2000) : root.brightnessAvailable ? 3000 : 60000
        running: true
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            if (root.backlight) sysBrightness.reload()
            else if (!getter.running && !findBacklight.running) getter.running = true
        }
    }
    // the night light is switched here (toggleNight), so its state is known; it is read back now and then in case
    // something else changed it (a Python each time on the native sessions): often while CONTROL is open, else rarely
    onNightWatchChanged: if (nightWatch && !nightProc.running) nightProc.running = true
    readonly property bool nightWatch: Ui.sidebar
    Timer {
        interval: Ui.sidebar ? 15000 : 120000
        running: true
        repeat: true
        triggeredOnStart: true
        onTriggered: { if (!nightProc.running) nightProc.running = true }
    }
}
