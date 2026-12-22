"""Run INDEX's actual download IPC handler and desktop menu logic in a private shell."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
def section(file, start, end):
    text = (root/file).read_text()
    return text[text.index(start):text.index(end, text.index(start))]

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    env = dict(PATH=os.environ["PATH"], HOME=tmp, XDG_RUNTIME_DIR=tmp, XDG_CONFIG_HOME=tmp,
               QT_QPA_PLATFORMTHEME="basic", QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
               DBUS_SESSION_BUS_ADDRESS="unix:path="+tmp+"/bus")
    handler = section("shell.qml",'        target: "download"', '        function add(')
    context = section("modules/desktop/DesktopIcons.qml", "    function context(", "    DesktopList {")
    menu = section("services/Locket.qml","    function isLocked(", "    function files(")
    (path/"shell.qml").write_text("""//@ pragma UseQApplication
import QtQuick
import Quickshell
import Quickshell.Io

ShellRoot {
    id: root
    property var screen: null
    property string pendingUrl: ""
    property string opened: ""
    property var actions: []
    property string called: ""
    function setOpen(key, shown) { opened = shown ? key : "" }
    function files(op, paths) { called = op + ":" + paths[0] }
    function offer(paths) { called = "send:" + paths[0] }
    function open(list, x, y, screen) { actions = list.filter(Boolean) }
    function desktopPathAction(path) { return {label:"Unpin"} }
    function prepare(url) { pendingUrl = url; opened = "dl" }
    function offered(type) { return false }
    IpcHandler {
        id: download
""" + handler.replace("Downloads.", "root.").replace("Panels.", "root.") + """
        function state(): string { return root.opened + ":" + root.pendingUrl }
    }
""" + menu + context.replace("const sx =", "const sx = 0 //").replace("const sy =", "const sy = 0 //")
        .replace("Icons.", "root.").replace("Nox.", "root.").replace("Menus.", "root.")
        .replace("Raven.", "root.").replace("Locket.", "root.") + """
    function action(label) { return actions.find(a => a.label === label) }
    Timer { interval: 2000; running: true; onTriggered: Qt.quit() }
    Component.onCompleted: {
        const path = "/tmp/test ą, b"
        context({shortcut:true,path:path},0,0)
        action("Send with RAVEN…").run()
        if (called !== "send:"+path) throw Error(called)
        action("Sign with LOCKET").run()
        if (called !== "sign:"+path || !action("Lock with LOCKET")) throw Error(called)
        context({shortcut:true,path:path+".gpg"},0,0)
        action("Unlock (LOCKET)").run()
        if (called !== "unlock:"+path+".gpg" || action("Lock with LOCKET")) throw Error(called)
        for (const entry of [{shortcut:true,path:path+"/"},{path:"/home"},{path:"trash:///"}]) {
            context(entry,0,0)
            if (action("Send with RAVEN…") || action("Lock with LOCKET")) throw Error("non-file")
        }
        const link = "https://example.org/a,b?x=1&y=%2B#here"
        if (download.prepare(link) !== "ready" || download.prepare("file:///tmp/test") !== "invalid"
            || pendingUrl !== link || opened !== "dl") throw Error("SIPHON handoff")
        console.log("HANDOFF_OK")
        Qt.callLater(Qt.quit)
    }
}
""")
    result = subprocess.run(["qs","--no-color","-p",tmp],env=env,stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT,text=True,timeout=8)
    assert result.returncode==0 and "HANDOFF_OK" in result.stdout, result.stdout[-1600:]
    print("Desktop menu and SIPHON handler OK")
