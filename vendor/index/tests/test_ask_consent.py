"""INDEX asked whether an app may do something (--choose consent; ZORIA's portal asks it for the system). Offscreen."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_files_queue import FILES, ROOT  # noqa: E402


def setUpModule():
    if "ZORIA_FILES_BIN" not in os.environ:
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


class AskConsent(unittest.TestCase):
    def ask(self, steps, *args):
        with tempfile.TemporaryDirectory(prefix="index-consent-") as d:
            env = {"PATH": "/usr/bin:/bin", "LANG": "C.UTF-8", "QT_QPA_PLATFORM": "offscreen", "HOME": d, "XDG_CONFIG_HOME": d + "/config", "XDG_DATA_HOME": d + "/data",
                   "XDG_STATE_HOME": d + "/state", "XDG_CACHE_HOME": d + "/cache", "XDG_RUNTIME_DIR": d, "ZORIA_FILES_ROOT": d + "/none"}
            r = subprocess.run([str(FILES), "--choose", "consent", *args, "--consent-for-test", steps], env=env, capture_output=True, text=True, timeout=60)
        self.assertNotIn("Sanitizer", r.stderr)
        return r.returncode, r.stdout.strip()

    def state(self, steps, *args):
        code, out = self.ask(steps, *args)
        self.assertEqual(code, 1)
        return json.loads(out)

    def test_what_it_gets_and_for_how_long(self):
        s = self.state("", "--about", "pictures", "--lasting", "--from-name", "Fox")["text"]
        self.assertEqual(s, ["Take pictures of the screen", "Fox wants to", "It sees every window you have open", "At any time, without asking again",
                             "You can take it back in Settings, Permissions"])
        self.assertEqual(self.state("", "--about", "pictures")["text"], ["Take pictures of the screen", "An app wants to", "It sees every window you have open"])
        for about in ("camera", "location", "wallpaper"):
            self.assertEqual(len(self.state("", "--about", about, "--lasting")["text"]), 5)

    def test_who_you_are(self):
        who = ("--about", "identity", "--name", "Ala Kowalska", "--login", "ala", "--from-name", "Fox")
        picture = str(ROOT / "packaging/index.svg")
        self.assertTrue(Path(picture).exists())
        self.assertEqual(self.state("", *who, "--picture", picture, "--reason", "To sign\nyour <b>recipes</b>")["text"],
                         ["Know who you are", "Fox wants to", "Ala Kowalska\nala", "It gets your name, your login and this picture",
                          "This once: it has to ask again next time", "It says: “To sign your <b>recipes</b>”"])
        for none in ("", "/nowhere.png", __file__):                                                # no picture, or one that is none: none is promised
            self.assertEqual(self.state("", *who, "--picture", none)["text"][2:4], ["Ala Kowalska\nala", "It gets your name and your login"])
        self.assertEqual(self.ask("deny", *who), (0, "deny"))
        self.assertEqual(self.ask("enter", *who), (0, "allow"))

    def test_another_question_keeps_the_systems_words(self):
        s = self.state("", "--about", "", "--title", "Allow <b>X</b>?", "--subtitle", "X wants it", "--body", "For good", "--from-name", "X")["text"]
        self.assertEqual(s, ["Allow <b>X</b>?", "X wants it", "For good"])

    def test_the_answers(self):
        self.assertEqual(self.ask("allow", "--about", "camera"), (0, "allow"))
        self.assertEqual(self.ask("enter", "--about", "camera"), (0, "allow"))
        self.assertEqual(self.ask("deny", "--about", "camera"), (0, "deny"))
        self.assertTrue(self.state("esc", "--about", "camera")["canAllow"])                      # no answer at all

    def test_an_enter_that_was_on_its_way_allows_nothing(self):
        self.assertFalse(self.state("hold,enter,allow", "--about", "camera")["canAllow"])
        self.assertEqual(self.ask("hold,enter,wait:600,enter", "--about", "camera"), (0, "allow"))


if __name__ == "__main__":
    unittest.main()
