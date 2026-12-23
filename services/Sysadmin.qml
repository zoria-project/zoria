// Sysadmin.qml — the way to SYSADMIN, a program of its own since 2026-12-23 (~/Projects/sysadmin, shipped in
// vendor/sysadmin, bin/zoria-sysadmin). Everything that opened the admin panel asks here: the program when it is built,
// else the panel inside the shell (modules/admin), which stays for a shell that has no program. ZORIA_ADMIN_PANEL=1
// keeps the panel (its tests).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root

    readonly property string program: Quickshell.shellPath("bin/zoria-sysadmin")
    readonly property bool panelOnly: (Quickshell.env("ZORIA_ADMIN_PANEL") || "") === "1"
    property bool built: false
    readonly property bool there: built && !panelOnly
    // looked for when the shell starts (shell.qml holds this). What is asked before the answer waits for it: the first
    // click on the processor in the bar opened the old panel, since only that click made anybody look.
    property bool known: panelOnly
    property var waiting: null
    function sure(then) { if (known) return true; waiting = then; look(); return false }

    // the panel's names for the views the program calls otherwise
    readonly property var renamed: ({ units: "service", disks: "devices", virt: "libvirt", ai: "aimodels" })

    function start(args) { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/app.sh"), "sysadmin"].concat(args)) }
    // the key, the bar, the dock and the menus: there it goes away, else it comes
    function toggle() {
        if (!sure(() => root.toggle())) return
        if (!there) { const v = !Ui.admin; Ui.closeOverlays(); Ui.admin = v; return }
        Ui.closeOverlays()
        start(["--toggle"])
    }
    // on one view, by its key ("" the one it was on)
    function open(view) {
        if (!sure(() => root.open(view))) return
        if (there) { Ui.closeOverlays(); start(view ? [renamed[view] || view] : ["--show"]); return }
        if (!Ui.admin) { Ui.closeOverlays(); Ui.admin = true }
        if (view) Admin.goTo(view)
    }
    function close() {
        Ui.admin = false
        if (there) start(["--hide"])
    }
    // a command typed into your SHELL there; false when nothing here can take it (a terminal window does then)
    function type(cmd, raw) {
        const line = raw ? String(cmd) : AdminTerm.forShell(cmd)
        if (there) {
            if (line.indexOf("\n") >= 0) return false
            Ui.closeOverlays()
            start(["--run", line])
            return true
        }
        if (!AdminTerm.available) return false
        if (!Ui.admin) toggle()
        AdminTerm.switchTo("user")
        AdminTerm.send("user", cmd, raw)
        AdminTerm.tty.focus()
        return true
    }

    function look() { probe.running = true }
    Process {
        id: probe
        command: ["sh", "-c", "[ -x \"$1\" ]", "sh", root.program]
        onExited: code => {
            root.built = code === 0
            root.known = true
            const then = root.waiting
            root.waiting = null
            if (then) then()
        }
    }
    Component.onCompleted: look()
}
