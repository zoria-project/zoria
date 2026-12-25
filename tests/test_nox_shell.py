"""NOX from the shell's side (services/Nox.qml): it is a program of its own (vendor/nox; tests/test_nox_vendor.py), the shell
hands it things and answers what it asks about the desktop. Nothing goes on a command line; desktop.md offers actions but
never a shell command, the session, a reload, a recording or NOX itself; every place it is offered in has its switch."""
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
read = lambda p: (ROOT / p).read_text()


class Desktop(unittest.TestCase):
    def test_an_action_runs_only_from_the_desktops_list(self):
        act = read("shell.qml").split("function act(action: string): string {")[1].split("\n        }")[0]
        self.assertLess(act.index("DesktopMd.allows(a)"), act.index("DesktopMd.run(a)"))
        md = read("services/DesktopMd.qml")
        refused = re.search(r"readonly property var refused: \[(.*?)\]", md).group(1)
        for r in ("cmd:", "rec:", "nox:", "ui:session", "ui:reload", "bug:report"):
            self.assertIn(f'"{r}"', refused)
        self.assertIn("if (!allows(id)) return false", md)
        self.assertIn('"```zoria"', md)

    def test_what_it_asks_is_there(self):
        door = read("shell.qml").split('target: "nox"')[1].split("IpcHandler {")[0]
        for fn in ("about", "desktop", "label", "act"):
            self.assertRegex(door, rf"function {fn}\(")
            self.assertIn(f'shell.call({{"{fn}"', read("vendor/nox/src/core.hpp"))
        for fn in ("look", "tell"):                                     # the colours a card shows; more about a part, read only
            self.assertRegex(door, rf"function {fn}\(")

    def test_no_secret_and_nothing_leaving_is_offered(self):
        md = read("services/DesktopMd.qml")
        code = "\n".join(line.split("//")[0] for line in md.splitlines())
        for never in ("Locket", "Raven", "Clipboard"):
            self.assertNotIn(never, code)
        self.assertIn("if (!parts.includes(what)) return", md)


class LocalOnly(unittest.TestCase):
    """PRESETS D45: the three screens carry the user's own words, whole; only its own window may change where it sends things."""

    def test_the_three_screens_say_what_the_user_wrote(self):
        window = read("vendor/nox/src/window.hpp")
        for line in ("There is no cloud.", "Are you sure you want to do this?",
                     "Cloud models do not exist in an imaginary cloud. They run on computers owned and controlled by private companies.",
                     "By enabling external inference, you are choosing to send information from your computer to someone else's infrastructure.",
                     "Your data leaves your machine.",
                     "Their privacy policies, retention rules and terms of service apply. ZORIA cannot guarantee what happens to your data once it leaves your computer.",
                     "Your machine. Your decision.",
                     "ZORIA believes that intelligence running on your computer should serve you, not its provider.",
                     "External inference is supported because your freedom to choose matters more than our preference for local computing.",
                     "You are deliberately overriding NOX's default privacy policy.", "L opsec."):
            self.assertIn('"' + line + '"', window, line)

    def test_no_setting_and_no_place_in_the_shell_can_allow_it(self):
        self.assertNotIn("noxExternal", read("services/Settings.qml") + read("config/Config.qml"))
        self.assertNotIn("external", read("services/Nox.qml"))
        taken = read("vendor/nox/src/core.hpp").split("void take(const QJsonObject& o) {")[1].split("\n    }")[0]
        self.assertEqual(re.findall(r'\{"(\w+)", &', taken), ["mode", "workspace", "serverArgs", "modelFile"])


class Wiring(unittest.TestCase):
    def test_it_is_a_program_of_its_own(self):
        self.assertRegex(read("services/Panels.qml"), r'key: "nox".*external: true, app: "nox"')
        self.assertNotIn("NoxPanel", read("shell.qml"))
        nox = read("services/Nox.qml")
        self.assertIn("nox --take <", nox)                                          # on its standard input, never as an argument
        self.assertIn("umask 077", nox)
        settings, config = read("services/Settings.qml"), read("config/Config.qml")
        for key in ("noxServer", "noxWorkspace", "noxModel", "noxWrite", "noxExec", "noxOutside"):       # kept only to be taken over
            self.assertRegex(settings, rf'group: "NOX", target: "config", key: "{key}".*editorOnly: true')
            self.assertRegex(config, rf"property string {key}:")
        self.assertIn("property bool noxInZoriafs: true", config)
        self.assertIn('zoriafs: "noxInZoriafs"', nox)
        self.assertIn('"NOX"', read("modules/settings/settingsPages.js"))

    def test_ways_in(self):
        self.assertIn('hint: "NOX"', read("services/Things.qml"))       # the launcher's, the clipboard's and the notices' menu
        self.assertIn('"Send to NOX"', read("modules/desktop/DesktopIcons.qml"))
        shortcuts = read("services/Shortcuts.qml")
        for a in ("nox:selection", "nox:clipboard"):
            self.assertIn(f'id: "{a}"', shortcuts)
        action = read("integrations/nemo/zoria-nox.nemo_action")
        self.assertIn('Exec=sh "@SHELL@/scripts/nox-send.sh" %F', action)
        script = read("scripts/nox-send.sh")
        self.assertIn("call=attachDir", script)
        self.assertIn("call=attachFile", script)
        self.assertEqual(subprocess.run(["sh", "-n", str(ROOT / "scripts/nox-send.sh")]).returncode, 0)

    def test_the_icon(self):
        self.assertTrue((ROOT / "assets/app-icons/zoria-nox.svg").exists())

    def test_quick_verbs(self):
        verb = read("services/Nox.qml").split("function verb(what, path, isDir) {")[1].split("\n    }")[0]
        self.assertIn("only after I agree", verb)                                   # a rename is suggested, then asked
        things = read("services/Things.qml")
        self.assertIn('Nox.verb("summarise", target, what.dir)', things)
        self.assertIn('Nox.verb("rename", target, false)', things)
        self.assertIn('ipc call nox verb "$verb" "$p" "$dir"', read("scripts/nox-send.sh"))
        self.assertIn("function verb(what: string, path: string, dir: bool)", read("shell.qml"))


class Mascot(unittest.TestCase):
    def test_the_cat(self):
        # a black cat with a white belly (PRESETS D40), four frames from zoria-assets nox-cat
        from PIL import Image
        for frame in ("idle", "blink", "work", "glance"):
            im = Image.open(ROOT / f"assets/nox/cat-{frame}.png").convert("RGBA")
            self.assertEqual(im.size, (32, 32))
            colours = {c for c in im.getdata() if c[3]}
            self.assertIn((20, 16, 22, 255), colours)                          # black
            self.assertIn((255, 255, 255, 255), colours)                       # the belly


if __name__ == "__main__":
    unittest.main()
