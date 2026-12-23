// RavenDrive.qml — RAVEN's drive in the shell (ROADMAP 27): folders kept the same on your computers and your phone,
// through a Syncthing of RAVEN's own (scripts/raven-sync.sh; INDEX shows the folders and the offers). The switch is
// Config.ravenDrive, off by default: on, the shell itself (not a hosted panel) starts it, now and at every start;
// off, it is stopped. The panel reads the state and shows this computer's id as a QR code for the phone to scan.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    readonly property bool keeper: Panels.hostKey === ""
    readonly property string script: Quickshell.shellPath("scripts/raven-sync.sh")
    readonly property string qrPath: (Quickshell.env("XDG_STATE_HOME") || (Quickshell.env("HOME") || "") + "/.local/state") + "/zoria/raven-sync-id.svg"
    property var state: ({})              // raven-sync.sh state: { running, id, devices, folders, offers, asking }
    property string error: ""
    property bool qrReady: false
    property int qrRevision: 0

    readonly property bool running: !!state.running
    readonly property string summary: !Config.ravenDrive ? "off"
        : error !== "" ? error
        : !running ? "starting…"
        : (state.folders || []).length + ((state.folders || []).length === 1 ? " folder" : " folders") + "  ·  "
          + (state.devices || []).length + ((state.devices || []).length === 1 ? " device" : " devices")
          + ((state.asking || []).length ? "  ·  " + state.asking.length + " asking to join" : "")

    function setOn(on) { Settings.set(Settings.schema.find(i => i.target === "config" && i.key === "ravenDrive"), !!on) }
    function refresh() { if (!stateProc.running) stateProc.running = true }
    function makeQr() {
        qrReady = false
        qrProc.command = ["sh", "-c", 'id=$(sh "$1" id) || { echo "$id"; exit 1; }; mkdir -p "$(dirname "$2")" && qrencode -t SVG -m 2 -o "$2" "$id" && echo ok',
                          "sh", script, qrPath]
        qrProc.running = true
    }

    // a computer met through RAVEN told its drive id (Raven.qml, "drive"): know it; its address is found on the network
    function pair(id, name) {
        pairProc.command = ["sh", script, "pair", String(id), String(name || "RAVEN")]
        pairProc.running = true
    }
    property bool again: false          // switched while the last switch was being done
    function apply() {
        if (!keeper) return
        if (ctl.running) { again = true; return }
        ctl.command = ["sh", script, Config.ravenDrive ? "start" : "stop"]
        ctl.running = true
    }
    readonly property bool wanted: Config.ravenDrive
    onWantedChanged: apply()
    Component.onCompleted: if (keeper && Config.ravenDrive) apply()

    Process {
        id: ctl
        onExited: if (root.again) { root.again = false; Qt.callLater(root.apply) }
        stdout: StdioCollector {
            onStreamFinished: {
                const t = text.trim()
                root.error = t.startsWith("error:") ? t.slice(6).trim() : ""
                if (!Config.ravenDrive) { root.state = ({}); Raven.setDriveId("") }
                root.refresh()
            }
        }
    }
    Process {
        id: stateProc
        command: ["sh", root.script, "state"]
        stdout: StdioCollector {
            onStreamFinished: {
                const t = text.trim()
                if (t.startsWith("error:")) { root.error = t.slice(6).trim(); root.state = ({}); return }
                try {
                    const was = root.state.id || ""
                    root.state = JSON.parse(t)
                    if (Config.ravenDrive && root.state.running) root.error = ""
                    const now = root.state.running ? (root.state.id || "") : ""
                    if (root.keeper && now !== was) Raven.setDriveId(now)      // RAVEN tells it to the computers it meets
                } catch (e) {}
            }
        }
    }
    Process {
        id: pairProc
        stdout: StdioCollector {
            onStreamFinished: {
                const t = text.trim()
                if (t.startsWith("error:")) root.error = t.slice(6).trim()
                root.refresh()
            }
        }
    }
    Process {
        id: qrProc
        stdout: StdioCollector {
            onStreamFinished: {
                const t = text.trim()
                root.qrReady = t.endsWith("ok")
                if (root.qrReady) root.qrRevision++
                else root.error = t.replace(/^error:\s*/, "") || "no QR code (is qrencode installed?)"
            }
        }
    }
}
