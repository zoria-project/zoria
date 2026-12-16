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


class LocalOnly(unittest.TestCase):
    """PRESETS D45: the three screens carry the user's own words, whole."""

    def test_the_three_screens_say_what_the_user_wrote(self):
        panel = read("modules/panels/NoxPanel.qml")
        for line in ("There is no cloud.", "Are you sure you want to do this?",
                     "Cloud models do not exist in an imaginary cloud. They run on computers owned and controlled by private companies.",
                     "By enabling external inference, you are choosing to send information from your computer to someone else's infrastructure.",
                     "Your data leaves your machine.",
                     "Their privacy policies, retention rules and terms of service apply. ZORIA cannot guarantee what happens to your data once it leaves your computer.",
                     "Your machine. Your decision.",
                     "ZORIA believes that intelligence running on your computer should serve you, not its provider.",
                     "External inference is supported because your freedom to choose matters more than our preference for local computing.",
                     "You are deliberately overriding NOX's default privacy policy.", "L opsec."):
            self.assertIn('"' + line + '"', panel, line)

    def test_the_override_is_three_clicks_and_no_setting(self):
        nox = read("services/Nox.qml")
        self.assertIn("if (step !== overrideStep || step < 1) return", nox)
        self.assertNotIn("noxExternal", read("services/Settings.qml") + read("config/Config.qml"))
        self.assertIn('if (external) args.push("--external")', nox)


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
        self.assertIn("property bool noxInZoriafs: true", config)
        self.assertRegex(settings, r'group: "NOX", target: "config", key: "noxInZoriafs".*noPreset: true')
        nox = read("services/Nox.qml")
        self.assertIn('zoriafs: "noxInZoriafs"', nox)
        self.assertIn('"--zoriafs", ZoriaFs.mountDir', nox)
        self.assertIn('cmd: "zoriafs"', nox)
        self.assertIn('if (a.name === "zoria")', nox)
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


class Mascot(unittest.TestCase):
    def test_the_cat_is_drawn_and_in_the_panel(self):
        # a black cat with a white belly (PRESETS D40), four frames from revish-assets nox-cat, crisp at whole multiples
        from PIL import Image
        for frame in ("idle", "blink", "work", "glance"):
            im = Image.open(ROOT / f"assets/nox/cat-{frame}.png").convert("RGBA")
            self.assertEqual(im.size, (32, 32))
            colours = {c for c in im.getdata() if c[3]}
            self.assertIn((20, 16, 22, 255), colours)                          # black
            self.assertIn((255, 255, 255, 255), colours)                       # the belly
        cat = read("components/NoxCat.qml")
        self.assertIn("smooth: false", cat)
        self.assertIn("Config.reducedMotion", cat)
        self.assertNotRegex(cat, r"property \w+ scale\b")                     # Item's own (Qt 6.12: FINAL)
        panel = read("modules/panels/NoxPanel.qml")
        self.assertIn("NoxCat { zoom: 4", panel)                              # before the first message
        self.assertIn("NoxCat { zoom: 2; visible: talk.count > 0", panel)     # beside the field after it


class Views(unittest.TestCase):
    def test_each_request_writes_a_message_of_its_own(self):
        nox = read("services/Nox.qml")
        self.assertIn("last.role === kind && !textBreak", nox)
        self.assertIn('case "request":\n            textBreak = true', nox)

    def test_a_listed_folder_is_one_row(self):
        files = read("components/NoxFiles.qml")
        self.assertIn("if (node.dirs[f.name]) { node.dirs[f.name].f = f; return false }", files)

    def test_labels_stay_inside_and_apart(self):
        self.assertIn("width - margin - 110 - (labelW / 2 + 4)", read("components/NoxNetwork.qml"))
        self.assertIn("prev + lineH", read("components/NoxFlow.qml"))


class JournalAndVerbs(unittest.TestCase):
    def test_what_you_let_it_do_is_kept(self):
        nox = read("services/Nox.qml")
        approve = nox.split("function approve(id, answer, feedback) {")[1].split("\n    }")[0]
        self.assertIn('note((answer === "deny" ? "refused"', approve)               # every answer to an approval
        run = nox.split("function runAction(id, action) {")[1].split("\n    }")[0]
        self.assertLess(run.index("DesktopMd.allows(action)"), run.index("note("))   # and each desktop action it did
        self.assertIn('"/revish/nox/journal.md"', nox)                              # on this computer, as markdown
        self.assertIn('label: "JOURNAL"', read("modules/panels/NoxPanel.qml"))

    def test_quick_verbs(self):
        nox = read("services/Nox.qml")
        verb = nox.split("function verb(what, path, isDir) {")[1].split("\n    }")[0]
        self.assertIn("attachPath(path, isDir)", verb)
        self.assertIn("only after I agree", verb)                                   # a rename is suggested, then asked
        launcher = read("modules/launcher/Launcher.qml")
        self.assertIn('Nox.verb("summarise", path, dir)', launcher)
        self.assertIn('Nox.verb("rename", path, false)', launcher)
        send = read("scripts/nox-send.sh")
        self.assertIn('ipc call nox verb "$verb" "$p" "$dir"', send)
        self.assertIn("function verb(what: string, path: string, dir: bool)", read("shell.qml"))


if __name__ == "__main__":
    unittest.main()
