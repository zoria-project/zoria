// Welcome.qml — the first-run welcome (PRESETS C8): pick a look, see what is missing and the one command that
// installs it, pick the default apps, learn the few keys that matter. Shown once, at the first start of a ReviSH session
// (Config.welcomeDone); >welcome in the launcher, or `ipc call welcome open`, opens it again.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components
import qs.modules.settings

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]

    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Ui.welcome && !Ui.authPending

    WlrLayershell.namespace: "revish-welcome"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    property int step: 0
    Connections { target: Ui; function onWelcomeStepChanged() { if (Ui.welcomeStep >= 0) { root.step = Ui.welcomeStep; Ui.welcomeStep = -1 } } }
    readonly property var steps: ["Look", "Missing", "Apps", "Keys"]

    // the first start is noticed in services/Ui.qml: this window is built only when it opens

    function finish() { Ui.finishWelcome() }
    function opened() {
        step = 0
        depsProc.running = true
        appsProc.running = true
        if (Ui.welcomeStep >= 0) { step = Ui.welcomeStep; Ui.welcomeStep = -1 }     // asked for before the window was built
    }
    onVisibleChanged: if (visible) opened()
    Component.onCompleted: if (visible) opened()                                     // built already open (shell.qml)

    // ---- what is installed: revish-helper install --deps-json (tools/helper/install.cpp)
    property var deps: []
    property bool depsRead: false
    readonly property var missing: deps.filter(d => !d.ok && (d.group === "required" || d.group === "recommended"))
    readonly property var optionalMissing: deps.filter(d => !d.ok && d.group === "optional")
    property bool showOptional: false
    readonly property var packages: missing.filter(d => d.fix.indexOf("sudo pacman") === 0).map(d => d.package)
    Process {
        id: depsProc
        command: [Quickshell.shellPath("bin/revish-helper"), "install", "--deps-json"]
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.deps = JSON.parse(text) } catch (e) { root.deps = [] }
                root.depsRead = true
            }
        }
    }
    function copy(text) { Quickshell.execDetached(["sh", "-c", "printf '%s' \"$1\" | wl-copy", "sh", text]) }
    function inTerminal(cmd) {
        Quickshell.execDetached([Config.terminal, "-e", "sh", "-c", cmd + "; echo; printf '[Enter] close'; read _"])
    }

    // ---- default apps: what is installed of the usual ones, and the browser the desktop opens links in
    property var terminals: []
    property var fileManagers: []
    property var browsers: []
    property string browser: ""
    readonly property var terminalNames: ["alacritty", "foot", "kitty", "wezterm", "konsole", "gnome-terminal", "xfce4-terminal", "ghostty"]
    readonly property var fileManagerNames: ["revish-files", "nemo", "nautilus", "dolphin", "thunar", "pcmanfm-qt", "pcmanfm", "caja"]
    readonly property var browserFiles: ["firefox", "librewolf", "zen", "chromium", "google-chrome", "brave-browser", "vivaldi-stable", "org.qutebrowser.qutebrowser", "epiphany"]
    Process {
        id: appsProc
        command: ["sh", "-c",
            "for c in " + root.terminalNames.join(" ") + "; do command -v $c >/dev/null 2>&1 && echo t:$c; done; "
            + "[ -x '" + Quickshell.shellPath("bin/revish-files") + "' -o -f '" + Quickshell.shellPath("tools/apps/files.cpp") + "' ] && echo f:revish-files; "
            + "for c in " + root.fileManagerNames.join(" ") + "; do [ \"$c\" != revish-files ] && command -v $c >/dev/null 2>&1 && echo f:$c; done; "
            + "for d in " + root.browserFiles.join(" ") + "; do for dir in ${XDG_DATA_HOME:-$HOME/.local/share} /usr/share /usr/local/share; do "
            + "[ -f \"$dir/applications/$d.desktop\" ] && { echo b:$d.desktop; break; }; done; done; "
            + "echo cur:$(xdg-settings get default-web-browser 2>/dev/null)"]
        stdout: StdioCollector {
            onStreamFinished: {
                const lines = text.split("\n")
                const pick = p => lines.filter(l => l.indexOf(p) === 0).map(l => l.slice(p.length))
                root.terminals = pick("t:")
                root.fileManagers = pick("f:")
                root.browsers = pick("b:")
                root.browser = (pick("cur:")[0] || "").trim()
            }
        }
    }
    function setBrowser(desktop) {
        Quickshell.execDetached(["xdg-settings", "set", "default-web-browser", desktop])
        browser = desktop
    }
    function appName(desktop) { return desktop.replace(/\.desktop$/, "").replace(/^org\.qutebrowser\./, "").replace(/-stable$/, "") }

    // ---- the keys worth knowing on day one, as they are bound now (revish-helper adapter keysheet), else the defaults
    function keyFor(label, fallback) {
        const hit = Hotkeys.fixed.find(b => String(b.label).toLowerCase().indexOf(label) === 0)
        return hit ? hit.key : fallback
    }
    readonly property var keys: [
        [keyFor("launcher", "Meta+Space"), "the launcher: apps, files, windows, commands, settings"],
        [keyFor("run " + Config.terminal, "Meta+Return"), "a terminal (" + Config.terminal + ")"],
        [keyFor("run " + Config.fileManager, "Meta+E"), "the file manager (" + Config.fileManager + ")"],
        [keyFor("close window", "Meta+Q"), "close the window"],
        ["Meta+1 … 4", "go to a workspace; with Shift, take the window along"],
        [keyFor("control", "Meta+C"), "the system menu: network, sound, power, lock, log out"],
        [keyFor("lock the screen", "Meta+L"), "lock the screen"],
        [keyFor("settings", "Meta+,"), "settings: every option, and the presets again"],
        [keyFor("this key sheet", "Meta+/"), "every key, as bound now"],
        [keyFor("bug report", "Meta+Shift+B"), "a bug report into ~/revish-bugs (nothing is sent)"]
    ]

    Rectangle {
        anchors.fill: parent
        color: Theme.scrim
    }

    Box {
        id: card
        anchors.centerIn: parent
        width: Math.min(980, parent.width - 60)
        height: Math.min(720, parent.height - 60)
        brackets: true
        color: Theme.glassOverlay
        focus: root.visible
        Keys.onEscapePressed: root.finish()
        Keys.onPressed: ev => {
            if (ev.key === Qt.Key_Right || ev.key === Qt.Key_PageDown) { root.step = Math.min(root.steps.length - 1, root.step + 1); ev.accepted = true }
            else if (ev.key === Qt.Key_Left || ev.key === Qt.Key_PageUp) { root.step = Math.max(0, root.step - 1); ev.accepted = true }
        }
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.pad + 6
            spacing: Theme.gap + 2

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Txt {
                        text: "Welcome to ReviSH"
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontLarge + 4
                        font.bold: true
                    }
                    Txt {
                        Layout.fillWidth: true
                        text: "Four short steps. Everything here can be changed later in Settings; Esc closes this at any point."
                        color: Theme.fgDim
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.Wrap
                    }
                }
                Btn { label: Theme.gClose; fontSize: 14; onClicked: root.finish() }
            }

            // the steps
            Row {
                spacing: 6
                Repeater {
                    model: root.steps
                    Btn {
                        required property string modelData
                        required property int index
                        label: (index + 1) + "  " + modelData
                        active: index === root.step
                        onClicked: root.step = index
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.lineDim }

            Flickable {
                id: page
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentHeight: body.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                Connections { target: root; function onStepChanged() { page.contentY = 0 } }

                Item {
                    id: body
                    width: page.width
                    implicitHeight: root.step === 0 ? look.implicitHeight
                        : root.step === 1 ? missingPage.implicitHeight
                        : root.step === 2 ? appsPage.implicitHeight : keysPage.implicitHeight

                    // ---- 1: the look
                    Column {
                        id: look
                        visible: root.step === 0
                        width: parent.width
                        spacing: 10
                        Txt {
                            width: parent.width
                            text: "Pick a look. Each preset is a whole desktop: bar, dock, launcher, window frames, colours, cursor and "
                                + "lock screen. Apply shows it at once; Undo goes back."
                            color: Theme.fgDim
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.Wrap
                        }
                        // built when the welcome opens, not at every start of the shell (twenty preset sketches)
                        Loader {
                            width: parent.width
                            active: root.visible
                            sourceComponent: Component { PresetGallery { mine: false } }
                        }
                    }

                    // ---- 2: what is missing
                    Column {
                        id: missingPage
                        visible: root.step === 1
                        width: parent.width
                        spacing: 8
                        Txt {
                            width: parent.width
                            wrapMode: Text.Wrap
                            font.pixelSize: Theme.fontSmall
                            color: Theme.fgDim
                            text: !root.depsRead ? "Looking…"
                                : root.missing.length === 0 ? "Everything ReviSH relies on is installed."
                                : root.missing.length + (root.missing.length === 1 ? " thing is" : " things are")
                                    + " missing. Each row says what it is for and the command that installs it; the shell works "
                                    + "without them, with that part left out."
                        }
                        RowLayout {
                            width: parent.width
                            visible: root.packages.length > 0
                            spacing: 8
                            Txt {
                                Layout.fillWidth: true
                                text: "sudo pacman -S --needed " + root.packages.join(" ")
                                font.family: Theme.terminalFont
                                font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                            }
                            Btn { label: "Copy"; onClicked: root.copy("sudo pacman -S --needed " + root.packages.join(" ")) }
                            Btn { label: "Install in a terminal"; active: true; onClicked: root.inTerminal("sudo pacman -S --needed " + root.packages.join(" ")) }
                        }
                        Repeater {
                            model: root.missing.concat(root.showOptional ? root.optionalMissing : [])
                            Rectangle {
                                id: dep
                                required property var modelData
                                width: missingPage.width
                                implicitHeight: depRow.implicitHeight + 14
                                radius: Theme.radius
                                color: Theme.bgAlt
                                border.width: 1
                                border.color: Theme.lineDim
                                RowLayout {
                                    id: depRow
                                    x: 10
                                    y: 7
                                    width: parent.width - 20
                                    spacing: 10
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        Txt {
                                            text: dep.modelData.what + (dep.modelData.group === "optional" ? "   (optional)" : "")
                                            font.bold: true
                                            font.pixelSize: Theme.fontSmall
                                        }
                                        Txt {
                                            Layout.fillWidth: true
                                            text: dep.modelData.why + "  ·  " + dep.modelData.fix
                                            color: Theme.fgDim
                                            font.pixelSize: Theme.fontSmall
                                            elide: Text.ElideRight
                                        }
                                    }
                                    Btn { label: "Copy"; onClicked: root.copy(dep.modelData.fix) }
                                    Btn { label: "Run"; onClicked: root.inTerminal(dep.modelData.fix) }
                                }
                            }
                        }
                        Btn {
                            visible: root.optionalMissing.length > 0
                            label: root.showOptional ? "Hide the optional ones" : "Show " + root.optionalMissing.length + " optional ones"
                            onClicked: root.showOptional = !root.showOptional
                        }
                    }

                    // ---- 3: default apps
                    Column {
                        id: appsPage
                        visible: root.step === 2
                        width: parent.width
                        spacing: 14
                        Repeater {
                            model: [
                                { title: "Terminal", note: "Meta+Return and every command that needs one", list: root.terminals,
                                  current: Config.terminal, choose: v => Settings.setConfig("terminal", v), name: v => v },
                                { title: "File manager", note: "Meta+E, the dock's Files and the desktop", list: root.fileManagers,
                                  current: Config.fileManager, choose: v => Settings.setConfig("fileManager", v), name: v => v },
                                { title: "Web browser", note: "What links open in, for every application (xdg-settings)", list: root.browsers,
                                  current: root.browser, choose: v => root.setBrowser(v), name: v => root.appName(v) }
                            ]
                            Column {
                                id: app
                                required property var modelData
                                width: appsPage.width
                                spacing: 4
                                Txt { text: app.modelData.title; font.bold: true }
                                Txt { text: app.modelData.note; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                                Flow {
                                    width: parent.width
                                    spacing: 6
                                    Repeater {
                                        model: app.modelData.list
                                        Btn {
                                            required property string modelData
                                            label: app.modelData.name(modelData)
                                            active: modelData === app.modelData.current
                                            onClicked: app.modelData.choose(modelData)
                                        }
                                    }
                                    Txt {
                                        visible: app.modelData.list.length === 0
                                        text: "None of the usual ones is installed; set one in Settings → Apps."
                                        color: Theme.fgFaint
                                        font.pixelSize: Theme.fontSmall
                                    }
                                }
                            }
                        }
                    }

                    // ---- 4: the keys
                    Column {
                        id: keysPage
                        visible: root.step === 3
                        width: parent.width
                        spacing: 6
                        Repeater {
                            model: root.keys
                            Row {
                                required property var modelData
                                width: keysPage.width
                                spacing: 14
                                Txt { width: 170; text: modelData[0]; font.bold: true; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                                Txt { width: parent.width - 184; text: modelData[1]; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                            }
                        }
                        Txt {
                            topPadding: 8
                            width: parent.width
                            wrapMode: Text.Wrap
                            text: "Type >welcome in the launcher to see this again."
                            color: Theme.fgFaint
                            font.pixelSize: Theme.fontSmall
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Txt {
                    Layout.fillWidth: true
                    text: (root.step + 1) + " / " + root.steps.length
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                }
                Btn { label: "Back"; enabled: root.step > 0; onClicked: root.step -= 1 }
                Btn {
                    label: root.step === root.steps.length - 1 ? "Start" : "Next"
                    active: true
                    onClicked: root.step === root.steps.length - 1 ? root.finish() : root.step += 1
                }
            }
        }

        Crt { anchors.fill: parent; z: 50; running: root.visible }
    }
}
