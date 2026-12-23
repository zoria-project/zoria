"""Exercise passive status lights, launcher portraits and STANDARD cards offscreen."""
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("qs"), "needs Quickshell")
class Cards(unittest.TestCase):
    def test_passive_lights(self):
        bar = (ROOT / "modules/bar/Bar.qml").read_text()
        bezel = bar.split("id: ledBezel", 1)[1].split("// ---------------- system load", 1)[0]
        for tag in ("POWER", "ACT", "NET", "BAT"):
            self.assertIn(f'tag: "{tag}"', bezel)
        self.assertNotRegex(bezel, r"MouseArea|TapHandler|onClicked")
        self.assertNotIn("StatusPopup", bar)

    def test_components(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ("config", "services", "components", "modules"):
                shutil.copytree(ROOT / name, root / name)
            for name in ("presets", "scripts", "assets"):
                (root / name).symlink_to(ROOT / name)
            surface = root / "modules/desktop/DesktopHare.qml"
            lines = surface.read_text().replace("PanelWindow {", "FloatingWindow {").splitlines()
            surface.write_text("\n".join(line for line in lines if not line.startswith(
                ("    anchors {", "    exclusionMode:", "    WlrLayershell.", "    mask:"))).replace(
                "    margins {", "    property QtObject margins: QtObject { property int left; property int right; property int bottom;"))
            for name in ("Burrow.qml", "HareFlight.qml"):
                layer = root / "modules/desktop" / name
                lines = layer.read_text().replace("PanelWindow {", "FloatingWindow {").splitlines()
                layer.write_text("\n".join(line for line in lines if not line.startswith(
                    ("    anchors {", "    margins.bottom:", "    exclusionMode:", "    WlrLayershell.", "    mask:"))))
            under = root / "components/GlassUnder.qml"            # the launcher's glass on Wayfire: a layer surface too
            lines = under.read_text().replace("PanelWindow {", "FloatingWindow {").splitlines()
            under.write_text("\n".join(line for line in lines if not line.startswith(
                ("    anchors {", "    margins {", "    exclusionMode:", "    WlrLayershell.", "    mask:"))))
            carry = root / "modules/launcher/Carry.qml"                       # what hangs by the pointer over other windows: not here
            carry.write_text(re.sub(r"\n    LazyLoader \{\n        active: root\.overScreen.*?\n    \}\n", "\n", carry.read_text(), flags=re.S))
            launcher = root / "modules/launcher/Launcher.qml"
            lines = launcher.read_text().replace("PanelWindow {", "FloatingWindow { implicitWidth: 1280; implicitHeight: 720").splitlines()
            launcher.write_text("\n".join(line for line in lines if not line.startswith(
                ("    anchors {", "    exclusionMode:", "    WlrLayershell.", "    BackgroundEffect."))))
            (root / "shell.qml").write_text("""
//@ pragma UseQApplication
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.modules.launcher
import qs.modules.desktop
import qs.modules.sidebar
import qs.components
ShellRoot {
    Launcher { id: launcher }
    function hasPortrait(item, size) {
        if (!item.visible) return false
        if (item instanceof AvatarDisc && item.width === size && item.height === size && item.children[1].ready)
            return true
        for (const child of item.children) if (hasPortrait(child, size)) return true
        return false
    }
    DesktopHare { id: rabbit }
    FloatingWindow {
        visible: true
        implicitWidth: 700
        implicitHeight: 420
        QuickTile { id: tile; x: 400; width: 125; glyph: "X"; title: "Long label to elide"; subtitle: "Long network name to elide" }
    }
    Timer {
        property int step: 0
        interval: 180; repeat: true; running: true
        onTriggered: {

            if (step === 0) {
                Config.tonal = true
                Config.launcherStyle = "menu"
                Ui.launcher = true
                rabbit.expanded = true
                rabbit.care("give")
                Theme.baseFontSmall = 19
                Avatar.path = Quickshell.env("PICTURE")
            }
            if (step > 0) {
                const disc = tile.children[0], words = tile.children[1]
                if (words.y + words.height > tile.height ||
                    (words.x < disc.x + disc.width && words.y < disc.y + disc.height))
                    console.log("overlap", step)
            }
            if (step === 4) {
                if (hasPortrait(launcher.contentItem, 36)) console.log("menu portrait")
                if (JSON.parse(rabbit.state()).open && JSON.parse(rabbit.state()).rooms.length === 1) console.log("burrow open")
                Config.tonal = false
                Config.surfaceStyle = "glass"
                Config.launcherStyle = "two-pane"
                Config.barPosition = "bottom"
                tile.compact = true
            }
            if (step === 8) {
                if (hasPortrait(launcher.contentItem, 64)) console.log("glass portrait")

                Qt.quit()
                return
            }
            step++
        }
    }
}
""")
            env = dict(PATH=os.environ["PATH"], HOME=tmp, XDG_RUNTIME_DIR=tmp,
                       PICTURE=str(next((ROOT / "assets").rglob("*.png"))),
                       QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                       QT_FORCE_STDERR_LOGGING="1", DBUS_SESSION_BUS_ADDRESS="disabled:",
                       ZORIA_TEST="1", ZORIA_NO_FS="1")
            result = subprocess.run(["qs", "--no-color", "-p", tmp], env=env, cwd=tmp,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=90)
            log = result.stdout
            self.assertIn("menu portrait", log, log[-1500:])
            self.assertIn("glass portrait", log, log[-1500:])
            self.assertIn("burrow open", result.stdout)
            self.assertEqual(json.loads(next(root.rglob("hare.json")).read_text())["bond"], 1)
            self.assertNotIn("overlap", log)
            self.assertNotRegex(log, r"(QuickTile|AvatarDisc)\.qml:\d+:.*(Error|Binding loop)")


if __name__ == "__main__":
    unittest.main()
