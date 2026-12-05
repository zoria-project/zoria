"""NOX's side in the shell (PRESETS D40): services/Nox.qml takes every event of the engine's protocol (tools/apps/nox.cpp)
and sends every command; the panel is registered and has its IPC; desktop.md offers actions but never a shell command,
the session, a reload, a recording or NOX itself; things reach NOX from a right click in the launcher and on the desktop,
from the file manager and from a key. The engine's own tests are tests/test_nox.py."""
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
read = lambda p: (ROOT / p).read_text()
EVENTS = ["hello", "state", "text", "task", "tool", "file", "context", "request", "approve", "ask", "action", "info", "error", "done"]
COMMANDS = ["send", "approve", "answer", "result", "stop", "reset", "workspace"]


class Protocol(unittest.TestCase):
    def test_every_event_is_handled(self):
        nox = read("services/Nox.qml")
        for ev in EVENTS:
            self.assertIn(f'case "{ev}":', nox, ev)
        header = read("tools/apps/nox.cpp") if (ROOT / "tools/apps/nox.cpp").exists() else ""
        for ev in re.findall(r"(\w+) \{", header.split("Events (stdout")[1].split("Commands (stdin")[0]) if header else []:
            self.assertIn(ev, EVENTS, f"the engine sends {ev}, the shell does not know it")

    def test_every_command_is_sent(self):
        nox = read("services/Nox.qml")
        for cmd in COMMANDS:
            self.assertRegex(nox, rf'cmd: "{cmd}"', cmd)

    def test_an_action_runs_only_from_the_desktops_list(self):
        nox = read("services/Nox.qml")
        body = nox.split("function runAction(id, action) {")[1].split("\n    }")[0]
        self.assertLess(body.index("DesktopMd.allows(action)"), body.index("DesktopMd.run(action)"))
        md = read("services/DesktopMd.qml")
        refused = re.search(r"readonly property var refused: \[(.*?)\]", md).group(1)
        for r in ("cmd:", "rec:", "nox:", "ui:session", "ui:reload", "bug:report"):
            self.assertIn(f'"{r}"', refused)
        self.assertIn("if (!allows(id)) return false", md)
        self.assertIn('"```revish"', md)


class Wiring(unittest.TestCase):
    def test_panel_ipc_and_settings(self):
        shell = read("shell.qml")
        self.assertIn('PanelLoader { wanted: Panels.isOpen("nox"); NoxPanel {} }', shell)
        self.assertIn('target: "nox"', shell)
        for fn in ("inject", "send", "attachFile", "attachDir", "attachText", "approve", "answer", "state", "desktop"):
            self.assertRegex(shell.split('target: "nox"')[1].split("IpcHandler {")[0], rf"function {fn}\(")
        self.assertIn('key: "nox"', read("services/Panels.qml"))
        settings, config = read("services/Settings.qml"), read("config/Config.qml")
        for key in ("noxServer", "noxWorkspace", "noxModel"):
            self.assertRegex(settings, rf'group: "NOX", target: "config", key: "{key}".*noPreset: true')
            self.assertRegex(config, rf"property string {key}:")
        self.assertIn('property string noxServer: "http://127.0.0.1:8080"', config)
        self.assertIn('"NOX"', read("modules/settings/settingsPages.js"))

    def test_three_views(self):
        panel = read("modules/panels/NoxPanel.qml")
        for view in ("NoxNetwork", "NoxFiles", "NoxFlow"):
            self.assertIn(view + " {", panel)
            self.assertTrue((ROOT / f"components/{view}.qml").exists(), view)
        for answer in ('"deny"', '"once"', '"always"'):
            self.assertIn(answer, panel)

    def test_ways_in(self):
        self.assertIn('"Send to NOX"', read("modules/launcher/Launcher.qml"))
        self.assertIn('"Send to NOX"', read("modules/desktop/DesktopIcons.qml"))
        shortcuts = read("services/Shortcuts.qml")
        for a in ("nox:selection", "nox:clipboard"):
            self.assertIn(f'id: "{a}"', shortcuts)
        action = read("integrations/nemo/revish-nox.nemo_action")
        self.assertIn('Exec=sh "@SHELL@/scripts/nox-send.sh" %F', action)
        script = read("scripts/nox-send.sh")
        self.assertIn("call=attachDir", script)
        self.assertIn("call=attachFile", script)
        self.assertEqual(subprocess.run(["sh", "-n", str(ROOT / "scripts/nox-send.sh")]).returncode, 0)

    def test_the_icon(self):
        self.assertTrue((ROOT / "assets/app-icons/revish-nox.svg").exists())


if __name__ == "__main__":
    unittest.main()
