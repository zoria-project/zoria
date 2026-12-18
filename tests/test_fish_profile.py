"""ZORIA's profile for interactive fish (ROADMAP 53): integrations/fish/conf.d/zoria-profile.fish.

Every fish here has a home and a configuration of its own, and an `eza` that only says what it was asked: nothing of
the real user's fish is read or written."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROFILE = ROOT / "integrations/fish/conf.d/zoria-profile.fish"


@unittest.skipUnless(shutil.which("fish"), "needs fish")
class FishProfile(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.home = Path(self.tmp.name)
        self.conf = self.home / ".config/fish"
        (self.conf / "conf.d").mkdir(parents=True)
        shutil.copy(PROFILE, self.conf / "conf.d/zoria-profile.fish")
        self.bin = self.home / "bin"
        self.bin.mkdir()
        (self.bin / "eza").write_text('#!/bin/sh\necho "EZA $*"\n')
        (self.bin / "eza").chmod(0o755)

    def tearDown(self):
        self.tmp.cleanup()

    def fish(self, command, interactive=True, eza=True, env=None):
        fish = shutil.which("fish")
        path = (str(self.bin) + ":" if eza else "") + "/usr/bin:/bin"
        if not eza:                                      # a PATH with everything but eza
            plain = self.home / "plain"
            plain.mkdir(exist_ok=True)
            for tool in ("ls", "sh", "env", "test", "uname", "cat", "id", "hostname", "tty", "stty", "mktemp", "rm", "sed", "grep", "sort", "tr", "dirname", "basename"):
                if shutil.which(tool) and not (plain / tool).exists():
                    (plain / tool).symlink_to(shutil.which(tool))
            path = str(plain)
        e = {"HOME": str(self.home), "XDG_CONFIG_HOME": str(self.home / ".config"), "XDG_DATA_HOME": str(self.home / ".local/share"),
             "XDG_STATE_HOME": str(self.home / ".local/state"), "XDG_CACHE_HOME": str(self.home / ".cache"), "PATH": path, "TERM": "dumb", **(env or {})}
        r = subprocess.run([fish, *(["-i"] if interactive else []), "-c", command], env=e, capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL)
        return r.stdout.strip()

    def test_listing_through_eza(self):
        self.assertEqual(self.fish("ls /tmp"), "EZA --group-directories-first --icons=auto /tmp")
        self.assertEqual(self.fish("ll"), "EZA --long --group-directories-first --icons=auto")
        self.assertEqual(self.fish("la x"), "EZA --long --all --group-directories-first --icons=auto x")

    def test_without_eza_the_system_ls_stays(self):
        out = self.fish("ls " + str(self.bin) + "; functions --details ls", eza=False)
        self.assertIn("eza", out.splitlines()[0])                       # the real ls listed the directory (the stub's name)
        self.assertNotIn("EZA", out)
        self.assertNotIn("zoria-profile", out)

    def test_scripts_get_nothing(self):
        out = self.fish("functions --details ls; functions --details ll", interactive=False)
        self.assertNotIn("zoria-profile", out)

    def test_switched_off_by_a_variable(self):
        self.assertNotIn("zoria-profile", self.fish("functions --details ls", env={"zoria_fish_profile": "off"}))

    def test_what_the_user_already_has_is_left_alone(self):
        (self.conf / "config.fish").write_text("alias ll 'echo mine-ll'\n")                    # read after conf.d: theirs wins
        (self.conf / "functions").mkdir()
        (self.conf / "functions/la.fish").write_text("function la\n    echo mine-la\nend\n")   # a function of their own
        self.assertEqual(self.fish("ll"), "mine-ll")
        self.assertEqual(self.fish("la"), "mine-la")
        self.assertTrue(self.fish("ls").startswith("EZA "))                                     # the one name they do not use
        self.assertEqual((self.conf / "config.fish").read_text(), "alias ll 'echo mine-ll'\n")

    def test_an_abbreviation_of_that_name_is_left_alone(self):
        (self.conf / "conf.d/00-mine.fish").write_text("abbr --add ll 'echo abbr'\n")
        self.assertNotIn("zoria-profile", self.fish("functions --details ll"))
        self.assertIn("zoria-profile", self.fish("functions --details ls"))

    def test_the_helper_leaves_no_function_behind(self):
        self.assertEqual(self.fish("functions -q __zoria_taken; echo $status"), "1")
        self.assertEqual(self.fish("functions -q __zoria_free; echo $status"), "1")

    def stand_in(self, name):
        (self.bin / name).write_text(f'#!/bin/sh\necho "{name.upper()} $*"\n')
        (self.bin / name).chmod(0o755)

    def test_the_shortcuts(self):
        self.stand_in("git")
        self.assertEqual(self.fish("lt"), "EZA --tree --level=2 --long --group-directories-first --icons=auto")
        self.assertEqual(self.fish("lta x"), "EZA --tree --level=2 --long --all --group-directories-first --icons=auto x")
        self.assertEqual(self.fish("cd /usr/share/fish; ...; pwd"), "/usr")
        self.assertEqual(self.fish("cd /usr/share/fish; ....; pwd"), "/")
        self.assertEqual(self.fish("g status"), "GIT status")
        self.assertEqual(self.fish("gcm words"), "GIT commit -m words")
        self.assertEqual(self.fish("gcad"), "GIT commit -a --amend")
        (self.home / "note.txt").write_text("kept")
        self.fish(f"backup {self.home}/note.txt")
        self.assertEqual((self.home / "note.txt.bak").read_text(), "kept")
        (self.home / "box").mkdir()
        (self.home / "box/in.txt").write_text("inside")
        self.fish(f"cd {self.home}; compress box/; rm -r box; decompress box.tar.gz")
        self.assertEqual((self.home / "box/in.txt").read_text(), "inside")

    def test_a_shortcut_needs_its_program_and_a_free_name(self):
        self.assertEqual(self.fish("functions -q g; echo $status", eza=False), "1")       # no git on that PATH: no g
        self.stand_in("git")
        self.stand_in("open")                                                               # a program of that name already
        self.stand_in("xdg-open")
        self.assertEqual(self.fish("open x"), "OPEN x")
        (self.conf / "config.fish").write_text("alias g 'echo mine-g'\n")
        self.assertEqual(self.fish("g"), "mine-g")
        (self.conf / "conf.d/00-mine.fish").write_text("function lt\n    echo mine-lt\nend\n")
        self.assertEqual(self.fish("lt"), "mine-lt")

    def test_the_shortcuts_alone_can_be_switched_off(self):
        self.stand_in("git")
        out = self.fish("functions -q lt; echo $status; functions -q g; echo $status; ls", env={"zoria_fish_extras": "off"})
        self.assertEqual(out.splitlines(), ["1", "1", "EZA --group-directories-first --icons=auto"])
        self.assertEqual(self.fish("functions -q lt; echo $status", env={"zoria_fish_profile": "off"}), "1")

    def test_without_eza_the_other_shortcuts_still_come(self):
        self.assertEqual(self.fish("cd /usr/share/fish; ...; pwd; functions -q lt; echo $status", eza=False).splitlines(), ["/usr", "1"])

    def test_bang_bang_is_bound_unless_the_key_is_taken(self):
        self.assertIn("__zoria_bang", self.fish("bind !"))
        (self.conf / "conf.d/00-mine.fish").write_text("bind ! 'commandline -i X'\n")
        self.assertNotIn("__zoria_bang", self.fish("bind !"))


@unittest.skipUnless(any((Path(d) / n).exists() for d in os.environ.get("PATH", "").split(":") for n in ("Hyprland", "wayfire")) and shutil.which("qs"),
                     "needs qs and a compositor")
class Installed(unittest.TestCase):
    def run_install(self, home, *args):
        e = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "ZORIA_", "REVISH_", "ZAIAC_"))}
        e.update(HOME=str(home))
        return subprocess.run(["sh", str(ROOT / "install.sh"), *args], env=e, stdin=subprocess.DEVNULL, capture_output=True, text=True)

    def test_installed_beside_the_users_configuration_and_removed_again(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            (home / ".config/fish").mkdir(parents=True)
            (home / ".config/fish/config.fish").write_text("# mine\nset -g mine 1\n")
            r = self.run_install(home, "--preset", "STANDARD", "--no-packages")
            target = home / ".config/fish/conf.d/zoria-profile.fish"
            self.assertTrue(target.is_file(), r.stdout[-800:] + r.stderr[-400:])
            self.assertEqual(target.read_text(), PROFILE.read_text())
            self.assertIn("fish profile", r.stdout)
            self.assertEqual((home / ".config/fish/config.fish").read_text(), "# mine\nset -g mine 1\n")
            r = self.run_install(home, "--preset", "STANDARD", "--no-packages", "--no-fish-profile")
            self.assertFalse(target.exists(), r.stdout[-600:])
            self.assertTrue((home / ".config/fish/conf.d/zoria.fish").is_file())                # the rest of the fish side stays
            self.run_install(home, "--preset", "STANDARD", "--no-packages")
            self.assertTrue(target.is_file())
            r = self.run_install(home, "--uninstall")
            self.assertFalse(target.exists(), r.stdout[-600:])
            self.assertEqual((home / ".config/fish/config.fish").read_text(), "# mine\nset -g mine 1\n")


if __name__ == "__main__":
    unittest.main()
