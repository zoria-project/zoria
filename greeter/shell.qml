// ZORIA greeter: a login screen for greetd, drawn by Quickshell (ROADMAP 16, PRESETS Q7). It looks like the ZORIA
// SDDM theme (the same keys: colours, font, corners, card or console layout), read from /etc/zoria/greeter.conf over the
// defaults in look.conf. greetd starts it through greeter/start.sh inside a labwc of its own; it asks greetd to start the
// chosen session and quits, and labwc goes with it.
// Keys: Tab moves, Enter logs in, F1 next session, F2 next user, F10 suspend, F11 restart, F12 shut down.
//
// Test hooks (environment): ZORIA_GREETER_LOOK a look file instead of /etc/zoria/greeter.conf, ZORIA_GREETER_SESSIONS
// a folder of session entries instead of /usr/share/wayland-sessions, ZORIA_GREETER_PASSWD a passwd file,
// ZORIA_GREETER_DRY=1 power buttons only say what they would do.
//@ pragma UseQApplication
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Quickshell.Services.Greetd

ShellRoot {
    id: shell

    // ---------------------------------------------------------------- the look: look.conf, then the preset's file
    property var look: ({})
    function parse(text) {
        const out = {}
        for (const raw of String(text).split("\n")) {
            const line = raw.trim()
            if (line === "" || line[0] === "#" || line[0] === "[") continue
            const eq = line.indexOf("=")
            if (eq > 0) out[line.slice(0, eq).trim()] = line.slice(eq + 1).trim()
        }
        return out
    }
    function v(key, fallback) { return look[key] !== undefined && look[key] !== "" ? look[key] : fallback }
    FileView {
        id: defaults
        path: Quickshell.shellPath("look.conf")
        blockLoading: true
    }
    FileView {
        id: preset
        path: Quickshell.env("ZORIA_GREETER_LOOK") || "/etc/zoria/greeter.conf"
        blockLoading: true
        printErrors: false
    }
    Component.onCompleted: {
        const base = parse(defaults.text())
        let mine = {}
        try { mine = parse(preset.text()) } catch (e) {}
        look = Object.assign(base, mine)
    }

    // ---------------------------------------------------------------- who and what can log in
    property var users: []
    FileView {
        id: passwd
        path: Quickshell.env("ZORIA_GREETER_PASSWD") || "/etc/passwd"
        blockLoading: true
        onLoaded: {
            const out = []
            for (const line of text().split("\n")) {
                const f = line.split(":")
                const uid = parseInt(f[2])
                if (f.length < 7 || uid < 1000 || uid >= 60000 || /(nologin|false)$/.test(f[6])) continue
                out.push(f[0])
            }
            shell.users = out
        }
    }
    property var sessions: []                      // [{ name, exec, desktop }]
    readonly property string sessionDir: Quickshell.env("ZORIA_GREETER_SESSIONS") || "/usr/share/wayland-sessions"
    Process {
        running: true
        // entries whose TryExec program is not installed are left out, as the desktop-entry spec and SDDM do
        command: ["sh", "-c", "for f in \"$1\"/*.desktop; do [ -f \"$f\" ] || continue; "
            + "t=$(sed -n 's/^TryExec=//p' \"$f\" | head -n 1); [ -z \"$t\" ] || command -v \"$t\" >/dev/null 2>&1 || continue; "
            + "printf '%s\\t%s\\t%s\\t%s\\n' \"$(basename \"$f\" .desktop)\" \"$(sed -n 's/^Name=//p' \"$f\" | head -n 1)\" "
            + "\"$(sed -n 's/^Exec=//p' \"$f\" | head -n 1)\" \"$(sed -n 's/^DesktopNames=//p' \"$f\" | head -n 1)\"; done", "sh", shell.sessionDir]
        stdout: StdioCollector {
            onStreamFinished: {
                const out = []
                for (const line of text.split("\n")) {
                    const f = line.split("\t")
                    if (f.length < 3 || f[2] === "") continue
                    out.push({ id: f[0], name: f[1] || f[0], exec: f[2].replace(/ ?%[a-zA-Z]/g, ""), desktop: (f[3] || f[0]).replace(/;$/, "") })
                }
                // ZORIA's own entries first
                out.sort((a, b) => (b.id.indexOf("zoria") === 0) - (a.id.indexOf("zoria") === 0) || a.name.localeCompare(b.name))
                shell.sessions = out
            }
        }
    }

    // ---------------------------------------------------------------- what was chosen last time (the greeter's own state)
    FileView {
        id: last
        path: Quickshell.statePath("last.json")
        printErrors: false
        blockLoading: true
    }
    function remembered() { try { return JSON.parse(last.text()) } catch (e) { return {} } }
    function remember(user, session) {
        try { last.setText(JSON.stringify({ user: user, session: session }) + "\n") } catch (e) {}
    }

    // ---------------------------------------------------------------- talking to greetd
    property string message: ""
    property bool failed: false
    property string prompt: ""                     // a second question (a code), answered in the password field
    property bool busy: false
    property var chosen: null
    signal clearPassword()

    function login(user, password, session) {
        failed = false
        message = ""
        if (!Greetd.available) { failed = true; message = "greetd is not running"; return }
        if (prompt !== "") { prompt = ""; busy = true; Greetd.respond(password); return }
        chosen = session
        pending = password
        busy = true
        Greetd.createSession(user)
    }
    property string pending: ""
    property real failedAt: 0
    Connections {
        target: Greetd
        function onAuthMessage(message, error, responseRequired, echoResponse) {
            if (!responseRequired) {
                shell.message = message
                shell.failed = error
                return
            }
            if (shell.pending !== "" && !echoResponse) {       // the password question: answered with what was typed
                const p = shell.pending
                shell.pending = ""
                Greetd.respond(p)
            } else {                                          // anything else (a code): asked in the password field
                shell.busy = false
                shell.prompt = message
                shell.clearPassword()
            }
        }
        function onAuthFailure(message) {
            shell.busy = false
            shell.failed = true
            shell.pending = ""
            shell.prompt = ""
            shell.failedAt = Date.now()
            shell.message = "Wrong password, or no such user"      // greetd's own words are PAM's codes (AUTH_ERR)
            shell.clearPassword()
        }
        function onReadyToLaunch() {
            const s = shell.chosen
            shell.remember(Greetd.user, s ? s.id : "")
            shell.message = "Starting " + (s ? s.name : "the session") + "…"
            // greeter/session.sh starts the entry and logs its output; greetd joins the words of its command with spaces
            // and runs them through sh, so none of them may hold a space or a quote: the script's path and the id only
            Greetd.launch(s ? [Quickshell.shellPath("session.sh"), s.id] : ["/bin/sh", "-l"],
                          ["XDG_SESSION_TYPE=wayland", "XDG_SESSION_DESKTOP=" + (s ? s.id : ""), "XDG_CURRENT_DESKTOP=" + (s ? s.desktop : "")], true)
        }
        function onError(error) {
            shell.busy = false
            if (Date.now() - shell.failedAt < 3000) return        // greetd's follow-up to a refused login says nothing more
            shell.failed = true
            shell.message = error
            shell.clearPassword()
        }
    }

    function power(what) {
        if (Quickshell.env("ZORIA_GREETER_DRY") === "1") { message = "would run: " + what; return }
        // by systemd, or by elogind where OpenRC starts the machine
        Quickshell.execDetached(["sh", "-c", "[ -d /run/systemd/system ] && exec systemctl \"$1\"; exec loginctl \"$1\"", "sh", what])
    }

    // ---------------------------------------------------------------- the screen (one per output)
    Variants {
        model: Quickshell.screens
        PanelWindow {
            id: screenWin
            required property var modelData
            screen: modelData
            anchors { top: true; bottom: true; left: true; right: true }
            exclusionMode: ExclusionMode.Ignore
            WlrLayershell.namespace: "zoria-greeter"
            WlrLayershell.layer: WlrLayer.Overlay
            readonly property bool primary: modelData === Quickshell.screens[0]
            WlrLayershell.keyboardFocus: primary ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
            color: shell.v("desktop", "#17181a")

            Login { anchors.fill: parent; g: shell; showPanel: screenWin.primary }
        }
    }
}
