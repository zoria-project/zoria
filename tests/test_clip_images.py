"""Private cliphist DB and a fake Wayland selection, even on a live desktop."""
import base64
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/clipboard.sh"
TOOL = ROOT / "bin/zoria-imaging"


@unittest.skipUnless(shutil.which("cliphist") and TOOL.exists(), "needs cliphist and zoria-imaging")
class ClipImages(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        tmp = tmp.name
        self.env = dict(PATH=tmp+":"+os.environ["PATH"], HOME=tmp, XDG_CACHE_HOME=tmp,
                        XDG_CONFIG_HOME=tmp, XDG_RUNTIME_DIR=tmp, LANG="C.UTF-8",
                        QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                        DBUS_SESSION_BUS_ADDRESS="disabled:", ZORIA_TEST="1", ZORIA_NO_FS="1")
        copy = self.root / "wl-copy"
        copy.write_text('#!/bin/sh\necho "$*" > "$HOME/type"\ncat > "$HOME/selection"\n')
        copy.chmod(0o755)
        self.image = (ROOT / "assets/wallpapers/vesper-supper.png").read_bytes()
        self.run_tool("cliphist", "store", data=self.image)

    def run_tool(self, *args, data=b"", check=True):
        return subprocess.run(args, input=data, capture_output=True, env=self.env, cwd=self.root,
                              check=check, timeout=90)

    @unittest.skipUnless(shutil.which("magick") and shutil.which("file"), "requires magick and file")
    def test_roundtrip(self):
        for fmt in ["png", "jpeg", "webp", "gif", "bmp", "tiff"]:
            with self.subTest(format=fmt):
                data = self.run_tool("magick", "-size", "320x210", "gradient:red-blue", fmt+":-").stdout
                self.run_tool("cliphist", "store", data=data)
                row = self.run_tool("sh", SCRIPT, "list").stdout.splitlines()[0]
                key, preview = row.split(b"\t", 1)
                self.assertIn(fmt.encode(), preview)
                raw = self.run_tool("sh", SCRIPT, "thumbnail", key).stdout
                png = base64.b64decode(raw.strip(), validate=True)
                self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
                self.assertEqual(struct.unpack(">II", png[16:24]), (112, 73))
                self.run_tool("sh", SCRIPT, "copy", key)
                self.assertEqual((self.root / "selection").read_bytes(), data)
                self.assertEqual((self.root / "type").read_text().strip(), "--type image/"+fmt)

    def test_reject(self):
        for data in (b"", b"not a PNG", self.image + bytes(16*1024*1024)):
            result = self.run_tool(TOOL, "clip-thumbnail", data=data, check=False)
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(result.stdout)
        for key in ("99999", "1\n2", "--help"):
            result = self.run_tool("sh", SCRIPT, "thumbnail", key, check=False)
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(result.stdout)
        self.assertFalse((self.root / "selection").exists())

    @unittest.skipUnless(shutil.which("qs"), "requires Quickshell")
    def test_preview(self):
        for name in ("config","services","components","modules"):
            shutil.copytree(ROOT / name, self.root / name)
        for name in ("presets","assets","scripts"):
            (self.root / name).symlink_to(ROOT / name)
        # Replace just the layer-shell surface for the offscreen Qt renderer.
        under = self.root / "components/GlassUnder.qml"            # the launcher's glass on Wayfire: a layer surface too
        lines = under.read_text().replace("PanelWindow {", "FloatingWindow {").splitlines()
        under.write_text("\n".join(line for line in lines if not line.startswith(
            ("    anchors {", "    margins {", "    exclusionMode:", "    WlrLayershell.", "    mask:"))))
        launcher = self.root / "modules/launcher/Launcher.qml"
        lines = launcher.read_text().replace("PanelWindow {", "FloatingWindow { implicitWidth: 1280; implicitHeight: 720").splitlines()
        launcher.write_text("\n".join(line for line in lines if not line.startswith(
            ("    anchors {", "    exclusionMode:", "    WlrLayershell.", "    BackgroundEffect."))))
        carry = self.root / "modules/launcher/Carry.qml"                       # what hangs by the pointer over other windows: not here
        carry.write_text(re.sub(r"\n    LazyLoader \{\n        active: root\.overScreen.*?\n    \}\n", "\n", carry.read_text(), flags=re.S))
        (self.root / "shell.qml").write_text("""
//@ pragma UseQApplication
import QtQuick
import Quickshell
import qs.services
import qs.components
import qs.config
import qs.modules.launcher
ShellRoot {
    Launcher { id: launcher }
    function ready(item) {
        if (!item.visible) return null
        if (item instanceof ClipThumbnail && item.children[0].status === Image.Ready) return item
        for (const child of item.children) {
            const found = ready(child)
            if (found) return found
        }
        return null
    }
    Timer {
        interval: 150; running: true; repeat: true
        property int count: 0
        property int step: 0
        property var modes: ["menu","looking-glass","deck"]
        onTriggered: {
            if (++count > 65) { console.log("timeout", Clipboard.backend, launcher.query, launcher.results.length); Qt.quit(); return }
            if (count === 1) { Config.launcherStyle = modes[step]; Ui.openClipboard(); return }
            const thumb = ready(launcher.contentItem)
            if (!thumb) return
            console.log("preview ready", modes[step])
            if (++step < modes.length) { Config.launcherStyle = modes[step]; return }
            Ui.launcher = false
            if (!thumb.png) console.log("preview released")
            Qt.quit()
        }
    }
}
""")
        result = self.run_tool("qs", "--no-color", "-p", self.root)
        log = (result.stdout + result.stderr).decode(errors="replace")
        for mode in ("menu","looking-glass","deck"):
            self.assertIn("preview ready "+mode, log, log[-1500:])
        self.assertIn("preview released", log)
        self.assertFalse((self.root / "selection").exists())


if __name__ == "__main__":
    unittest.main()
