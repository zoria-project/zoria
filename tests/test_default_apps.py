"""The default applications, picked from what is installed (Settings → Default apps; tools/helper/apps.cpp): the
choices are the entries that offer themselves for a kind (MimeType=, or the TerminalEmulator category), the choice goes
where every program looks (mimeapps.list through xdg-mime; xdg-terminals.list for the terminal). Everything here is in
temporary folders: the user's own defaults are never read or written."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/revish-helper"


@unittest.skipUnless(shutil.which("xdg-mime"), "xdg-mime is not installed")
class DefaultApps(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        self.apps = base / "data/applications"
        self.apps.mkdir(parents=True)
        (base / "config").mkdir()
        self.base = base
        self.env = {"HOME": str(base / "home"), "XDG_DATA_HOME": str(base / "data"), "XDG_DATA_DIRS": str(base / "none"),
                    "XDG_CONFIG_HOME": str(base / "config"), "PATH": os.environ["PATH"]}
        self.entry("alpha-browser", "Alpha", "alpha --new-window %U", "x-scheme-handler/http;x-scheme-handler/https;text/html;")
        self.entry("beta-browser", "Beta", "beta %u", "x-scheme-handler/https;")
        self.entry("viewer", "Viewer", "viewer %F", "image/png;image/jpeg;application/pdf;")
        self.entry("term-one", "Term One", "term-one", "", "System;TerminalEmulator;")
        self.entry("term-two", "Term Two", "/usr/bin/term-two --login", "", "TerminalEmulator;")
        self.entry("hidden", "Hidden", "hidden %u", "x-scheme-handler/https;", extra="NoDisplay=true\n")

    def tearDown(self):
        self.tmp.cleanup()

    def entry(self, name, title, exec_, mimes, categories="", extra=""):
        (self.apps / f"{name}.desktop").write_text(
            f"[Desktop Entry]\nType=Application\nName={title}\nExec={exec_}\nIcon={name}\nMimeType={mimes}\nCategories={categories}\n{extra}")

    def run_(self, *args):
        return subprocess.run([str(HELPER), "apps", *args], env=self.env, capture_output=True, text=True, timeout=60)

    def choices(self):
        return json.loads(self.run_("choices").stdout)

    def test_the_choices_are_what_offers_itself_and_nothing_hidden(self):
        c = self.choices()
        self.assertEqual([x["name"] for x in c["browser"]["choices"]], ["Alpha", "Beta"])
        self.assertEqual([x["name"] for x in c["terminal"]["choices"]], ["Term One", "Term Two"])
        self.assertEqual([x["name"] for x in c["imageViewer"]["choices"]], ["Viewer"])
        self.assertEqual([x["name"] for x in c["pdfViewer"]["choices"]], ["Viewer"])
        self.assertEqual(c["email"]["choices"], [])
        self.assertEqual(c["browser"]["choices"][0]["exec"], "alpha --new-window")       # field codes are not part of a command
        self.assertEqual(c["browser"]["choices"][0]["icon"], "alpha-browser")

    def test_a_choice_is_kept_where_every_program_looks(self):
        r = self.run_("set", "browser", "alpha-browser.desktop")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(json.loads(r.stdout), {"key": "browser", "id": "alpha-browser.desktop", "exec": "alpha --new-window"})
        kept = (self.base / "config/mimeapps.list").read_text()
        for mime in ("x-scheme-handler/https", "x-scheme-handler/http", "text/html"):
            self.assertIn(f"{mime}=alpha-browser.desktop", kept)
        self.assertEqual(self.choices()["browser"]["current"], "alpha-browser.desktop")
        # one that opens only https is not made the default for what it never offered
        self.assertEqual(self.run_("set", "browser", "beta-browser.desktop").returncode, 0)
        kept = (self.base / "config/mimeapps.list").read_text()
        self.assertIn("x-scheme-handler/https=beta-browser.desktop", kept)
        self.assertIn("text/html=alpha-browser.desktop", kept)

    def test_the_whole_family_goes_with_the_choice(self):
        self.entry("pictures", "Pictures", "pictures %F", "image/png;image/jpeg;image/tiff;image/x-raw;audio/mpeg;")
        self.entry("tunes", "Tunes", "tunes %U", "audio/mpeg;audio/flac;audio/x-opus+ogg;video/mp4;text/html;")
        self.assertEqual(self.run_("set", "imageViewer", "pictures.desktop").returncode, 0)
        self.assertEqual(self.run_("set", "musicPlayer", "tunes.desktop").returncode, 0)
        kept = (self.base / "config/mimeapps.list").read_text()
        for mime in ("image/png", "image/jpeg", "image/tiff", "image/x-raw"):
            self.assertIn(f"{mime}=pictures.desktop", kept)                    # every picture it opens, not only PNG
        for mime in ("audio/mpeg", "audio/flac", "audio/x-opus+ogg"):
            self.assertIn(f"{mime}=tunes.desktop", kept)
        self.assertNotIn("audio/mpeg=pictures.desktop", kept)                # not what belongs to another kind
        self.assertNotIn("video/mp4=tunes.desktop", kept)
        self.assertNotIn("text/html=", kept)

    def test_the_terminal_goes_first_in_its_list(self):
        self.assertEqual(self.choices()["terminal"]["current"], "")
        self.assertEqual(self.run_("set", "terminal", "term-one.desktop").returncode, 0)
        r = self.run_("set", "terminal", "term-two.desktop")
        self.assertEqual(json.loads(r.stdout)["exec"], "/usr/bin/term-two --login")
        self.assertEqual((self.base / "config/xdg-terminals.list").read_text(), "term-two.desktop\nterm-one.desktop\n")
        self.assertEqual(self.choices()["terminal"]["current"], "term-two.desktop")

    def test_what_is_not_a_choice_is_refused_and_changes_nothing(self):
        for key, ident in (("browser", "viewer.desktop"), ("browser", "missing.desktop"), ("browser", "hidden.desktop"),
                           ("browser", "../alpha-browser.desktop"), ("nonsense", "alpha-browser.desktop"), ("terminal", "alpha-browser.desktop")):
            self.assertNotEqual(self.run_("set", key, ident).returncode, 0, (key, ident))
        self.assertFalse((self.base / "config/mimeapps.list").exists())
        self.assertFalse((self.base / "config/xdg-terminals.list").exists())

    def test_the_page_picks_and_never_asks_for_a_name(self):
        page = (ROOT / "modules/settings/DefaultAppsPage.qml").read_text()
        self.assertIn("DefaultApps.choose(kindRow.modelData, option.modelData.id)", page)
        self.assertIn('DefaultAppsPage { width: rows.width; visible: !root.searching && root.group === "DEFAULT APPS" }', (ROOT / "modules/panels/SettingsPanel.qml").read_text())
        self.assertNotIn("(.desktop ID)", (ROOT / "tools/helper/settings.cpp").read_text())


if __name__ == "__main__":
    unittest.main()
