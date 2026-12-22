"""The shell's own icon theme (zoria-helper shell-icons, tools/helper/native.cpp): isolated from KDE, validated, and wired into the supervisor."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/zoria-helper"
SOURCE = ROOT / "tools/helper/native.cpp"


def run(env, *args):
    subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True)
    return subprocess.run([str(HELPER), "shell-icons", *args], env={**os.environ, **env}, capture_output=True, text=True)


class ShellIcons(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        theme = base / "data/icons/Colourful"
        theme.mkdir(parents=True)
        (theme / "index.theme").write_text("[Icon Theme]\nName=Colourful\n")
        mono = base / "data/icons/Plain-Mono"
        mono.mkdir()
        (mono / "index.theme").write_text("[Icon Theme]\nName=Plain Mono\nComment=a monochrome set\n")
        self.env = {"ZORIA_BASE_CONFIG_HOME": str(base / "config"), "XDG_DATA_HOME": str(base / "data"), "XDG_DATA_DIRS": str(base / "none"),
                    "HOME": str(base / "home")}
        self.base = base

    def tearDown(self):
        self.tmp.cleanup()

    def test_set_get_clear_round_trip(self):
        self.assertEqual(run(self.env, "get").stdout.strip(), "")
        self.assertEqual(run(self.env, "set", "Colourful").stdout.strip(), "Colourful")
        self.assertEqual(run(self.env, "get").stdout.strip(), "Colourful")
        self.assertEqual(run(self.env, "mono").stdout.strip(), "false")
        run(self.env, "clear")
        self.assertEqual(run(self.env, "get").stdout.strip(), "")

    def test_monochrome_follows_the_chosen_theme(self):
        self.assertEqual(run(self.env, "set", "Plain-Mono").returncode, 0)
        self.assertEqual(run(self.env, "mono").stdout.strip(), "true")

    def test_only_installed_plain_names_are_accepted(self):
        for bad in ("Missing", "../Colourful", "/etc", "a/b", "", "x;rm -rf"):
            r = run(self.env, "set", bad)
            self.assertNotEqual(r.returncode, 0, bad)
        self.assertFalse((self.base / "config/zoria/icon-theme").exists())

    def test_nothing_of_the_desktop_is_written(self):
        run(self.env, "set", "Colourful")
        written = sorted(str(p.relative_to(self.base)) for p in self.base.rglob("*") if p.is_file() and "data/icons" not in str(p))
        self.assertEqual(written, ["config/zoria/icon-theme"])

    def test_a_vanished_theme_falls_back_to_the_desktop(self):
        run(self.env, "set", "Colourful")
        (self.base / "data/icons/Colourful/index.theme").unlink()
        self.assertEqual(run(self.env, "get").stdout.strip(), "")


class Wiring(unittest.TestCase):
    def test_supervisor_passes_the_theme_and_never_touches_kde(self):
        text = (ROOT / "scripts/session.sh").read_text()
        self.assertIn("QS_ICON_THEME", text)
        self.assertIn("zoria-helper\" shell-icons get", text)
        self.assertNotIn("kdeglobals", text)
        self.assertEqual(subprocess.run(["sh", "-n", str(ROOT / "scripts/session.sh")]).returncode, 0)

    def test_the_script_does_not_name_kde_files(self):
        text = SOURCE.read_text()
        code = text[text.index("namespace shellicons"):text.index("}  // namespace shellicons")]
        for word in ("kdeglobals", "kwriteconfig", "qt6ct", "KIconLoader"):
            self.assertNotIn(word, code)

    def test_setting_is_registered_outside_presets(self):
        src = (ROOT / "services/Settings.qml").read_text()
        i = src.index('key: "shellIconTheme"')
        line = src[i:src.index("},", i)]
        self.assertIn("noPreset: true", line)
        self.assertIn('type: "shellicon"', line)
        self.assertRegex((ROOT / "config/Config.qml").read_text(), r'property string shellIconTheme: ""')
        self.assertNotIn("kde-input.sh", src[src.index("function chooseShellIcons"):src.index("property var fontFamilies")])

    def test_zorias_own_programs_have_their_pictures_without_an_icon_theme(self):
        """STRATA's window wore the shell's hare until the package that installs its icon (the user, 2026-12-22)."""
        src = (ROOT / "services/Icons.qml").read_text()
        listed = json.loads(src.split("readonly property var shipped: ")[1].split("\n")[0])
        here = {p.stem for p in (ROOT / "assets/app-icons").glob("*.svg")} - {"zoria", "zoria-mark", "zoria-mono"}      # those are the shell's own mark
        self.assertEqual(set(listed), here)


if __name__ == "__main__":
    unittest.main()
