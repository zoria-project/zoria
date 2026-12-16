// The login screen belongs to SDDM. Its theme changes independently of the session locker.
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import qs.components

SettingCard {
    id: card
    readonly property string script: Quickshell.shellPath("scripts/install-sddm.sh")
    readonly property bool selected: overrideFile.text().trim() === "[Theme]\nCurrent=revish"
    property string problem: ""

    FileView {
        id: overrideFile
        path: "/etc/sddm.conf.d/zz-revish.conf"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
    }
    Process {
        id: action
        onExited: code => {
            overrideFile.reload()
            if (code !== 0) card.problem = "Could not finish. Check SDDM and your terminal settings."
        }
        onRunningChanged: if (running) card.problem = ""
    }
    function run(mode) {
        if (action.running) return
        // Keep the shell unprivileged. sudo prompts only inside the user's terminal.
        action.command = mode === "--preview"
            ? ["sh", script, mode]
            : [Config.terminal, "-e", "sh", "-c",
               'sh "$1" "$2" || { echo "Press Enter to close"; read -r answer; exit 1; }', "sh", script, mode]
        action.running = true
    }
    SettingAction {
        title: "SDDM login screen"
        note: card.problem || (action.running ? "Waiting for the preview or terminal to close…"
            : "Preview the current preset before changing the login screen for all users.")
        Btn { label: "Preview"; enabled: !action.running; onClicked: card.run("--preview") }
    }
    SettingAction {
        separator: true
        title: card.selected ? "ZORIA selected" : "Use ZORIA at login"
        note: "Follows preset changes. Requires sudo and takes effect at the next login."
        Btn {
            label: card.selected ? "Restore previous" : "Apply"
            enabled: !action.running
            confirm: true
            onClicked: card.run(card.selected ? "--restore" : "--apply")
        }
    }
}
