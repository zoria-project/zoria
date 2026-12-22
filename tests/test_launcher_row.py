"""The launcher's row: its two texts take their width from the text alone, never from the implicitWidth of an eliding Text,
which loops ("Binding loop detected") when rows made in a hidden list are shown. The row is cut out of Launcher.qml and
run off screen, filtered, hidden and shown again; the private sessions of launcher_scan.py do not bring the loop out."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HEAD = """import QtQuick
import Quickshell
FloatingWindow {
    id: w
    implicitWidth: 680; implicitHeight: 520; visible: true
    component Txt: Text { font.family: "Inter"; font.pixelSize: 14; font.features: ({tnum: 1}); verticalAlignment: Text.AlignVCenter }
    QtObject { id: root; property bool scanMode: true }
    QtObject { id: preview; property bool visible: false; property int width: 0 }
    property string q: ""
    property bool on: true
    property int n: 0
    property var all: [["Files", "File Manager"], ["Firefox", "Web Browser"], ["Text Editor", "A cabinet with very many drawers and then some more of them"],
                       ["A long name of everything kept since the beginning of time and longer still, to the very end", "Tool"], ["Terminal", ""]]
    ListView {
        anchors.fill: parent
        visible: w.on
        model: w.all.filter(x => x[0].toLowerCase().includes(w.q)).map(x => ({kind: "app", name: x[0], entry: {name: x[0], genericName: x[1]}}))
        delegate: Rectangle {
            id: rowItem
            required property var modelData
            required property int index
            readonly property bool sel: index === 0
            readonly property string kind: modelData.kind
            width: ListView.view.width; height: 34
            Row {
                anchors.fill: parent; anchors.leftMargin: 8; spacing: 10
"""
TAIL = """
        }
    }
    Timer {
        interval: 60; running: true; repeat: true
        onTriggered: {
            w.n++
            w.q = ["", "f", "fi", "te", "a", ""][w.n % 6]
            w.on = w.n % 7 !== 0
            if (w.n % 11 === 0) root.scanMode = !root.scanMode
            if (w.n > 70) { console.log("ROWS DONE"); Qt.quit() }
        }
    }
}
"""


@unittest.skipUnless(shutil.which("qs"), "needs quickshell")
class Row(unittest.TestCase):
    def test_no_width_loops(self):
        s = (ROOT / "modules/launcher/Launcher.qml").read_text()
        at = s.index('width: rowItem.kind === "clip"')
        row = s[s.rindex("Txt {", 0, at):s.index("                    MouseArea {", at)]
        row = re.sub(r"Theme\.\w+", '"black"', row.replace("Theme.fontSmall", "12").replace("Theme.fontNormal", "14"))
        with tempfile.TemporaryDirectory(prefix="zoria-row-") as d:
            (Path(d) / "run").mkdir(mode=0o700)
            (Path(d) / "shell.qml").write_text(HEAD + row + TAIL)
            env = {"PATH": os.environ["PATH"], "HOME": d, "XDG_RUNTIME_DIR": d + "/run", "XDG_DATA_DIRS": "/usr/share", "LANG": "C.UTF-8", "QT_QPA_PLATFORM": "offscreen"}
            r = subprocess.run(["qs", "-p", d + "/shell.qml"], env=env, capture_output=True, text=True, timeout=60)
        out = r.stdout + r.stderr
        self.assertIn("ROWS DONE", out)
        self.assertNotIn("Binding loop", out)


if __name__ == "__main__":
    unittest.main()
