"""install.sh's questions (the compositors, the look, optional software, what ReviSH's features use, the author's other
programs from GitHub) and the plan it shows. Run with --plan: nothing is installed, downloaded or changed; the packages
"on this computer" and GitHub's answers are stand-ins (REVISH_INSTALL_INSTALLED, tests/fixtures/github)."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Wizard(unittest.TestCase):
    def run_(self, answers, installed="quickshell hyprland", args=("--plan",), dmi="Some Laptop", extra=None):
        with tempfile.TemporaryDirectory() as tmp:
            a = Path(tmp) / "answers"
            a.write_text("\n".join(answers) + "\n")
            env = dict(os.environ, REVISH_INSTALL_ANSWERS=str(a), REVISH_INSTALL_INSTALLED=installed, REVISH_INSTALL_GITHUB=str(ROOT / "tests/fixtures/github"),
                       REVISH_DMI=dmi, NO_COLOR="1", XDG_CACHE_HOME=str(Path(tmp) / "cache"), **(extra or {}))
            r = subprocess.run(["sh", str(ROOT / "install.sh"), *args], env=env, capture_output=True, text=True, timeout=120, stdin=subprocess.DEVNULL)
            self.assertFalse((Path(tmp) / "cache/revish/install").exists(), "--plan downloads nothing")
            return r

    # the answers, in order: compositors, look, terminals, file managers, browsers, media, virtual machines, containers,
    # local AI, login screen, ReviSH's own, GitHub (y/n), which programs
    QUIET = ["", "", "", "", "", "", "", "", "", "", "", "n"]

    def plan(self, out):
        return out[out.index("The plan"):]

    def test_nothing_chosen_is_a_plan_with_nothing_to_add(self):
        r = self.run_(self.QUIET)
        self.assertEqual(r.returncode, 0, r.stderr)
        plan = self.plan(r.stdout)
        self.assertIn("nothing to add", plan)
        self.assertIn("the look: STANDARD", plan)
        self.assertNotIn("pacman -U", plan)
        self.assertIn("--plan: nothing was changed.", plan)

    def test_at_least_one_compositor_and_at_most_the_three(self):
        r = self.run_(["", "9", "2 3"] + self.QUIET[1:], installed="quickshell")
        self.assertEqual(r.stdout.count("ReviSH needs one of them."), 2)          # none, then a number that is no compositor
        plan = self.plan(r.stdout)
        self.assertRegex(plan, r"pacman -S --needed wayfire labwc\b")
        self.assertIn("labwc gets its configuration", plan)                        # newly chosen: written for it
        self.assertIn("--labwc", plan)
        here = self.plan(self.run_(self.QUIET, installed="quickshell hyprland labwc").stdout)
        self.assertNotIn("--labwc", here)                                          # one that is here already keeps its own

    def test_what_is_picked_and_missing_is_in_one_command(self):
        answers = ["2", "3", "1 2", "1", "", "1", "1 2 3", "", "1", "", "", "n"]
        plan = self.plan(self.run_(answers, installed="quickshell hyprland alacritty mpv").stdout)
        line = next(ln for ln in plan.splitlines() if "pacman -S" in ln)
        self.assertEqual(line.split("--needed ")[1].split(), ["wayfire", "foot", "nemo", "qemu-full", "libvirt", "virt-manager", "llama-cpp"])   # not alacritty, not mpv: here already
        self.assertIn("the look: CARBON", plan)

    def test_the_authors_programs_come_from_githubs_own_answer(self):
        r = self.run_(self.QUIET[:-1] + ["y", "a"])
        out = r.stdout
        self.assertRegex(out, r"1\s+hoard\s+v9\.9\.9")
        for gone in ("someone-elses", "old-thing", "no-package"):                  # a fork, an archive, nothing pacman installs
            self.assertNotIn(gone, out)
        self.assertNotIn("evil.example", out)                                      # only GitHub's own release addresses
        self.assertNotIn("tally", self.plan(out))
        plan = self.plan(out)
        self.assertIn("https://github.com/Re-V0/hoard/releases/download/v9.9.9/hoard-9.9.9-1-x86_64.pkg.tar.zst", plan)
        self.assertRegex(plan, r"sudo pacman -U \S+/revish/install/hoard-9\.9\.9-1-x86_64\.pkg\.tar\.zst")
        self.assertNotIn(".sig", plan)
        self.assertIn("not verified by a signature", plan)                         # said, not hidden

    def test_a_look_for_one_kind_of_machine_is_offered_only_there(self):
        self.assertNotIn("ATTACHE", self.run_(self.QUIET).stdout)
        there = self.run_(self.QUIET, dmi="ThinkPad T42").stdout
        for name in ("ATTACHE", "BENTO (of ATTACHE)", "MEMO (of ATTACHE)"):
            self.assertIn(name, there)

    def test_no_one_to_ask_is_the_setup_alone_as_before(self):
        text = (ROOT / "install.sh").read_text()
        self.assertIn('exec "$helper" install ${preset:+--preset "$preset"} $pass', text)
        for flag in ("--check", "--uninstall", "--deps-json", "--help"):
            self.assertIn(flag, text.split("exec \"$helper\" install \"$@\"")[0].splitlines()[-1], flag)
        r = subprocess.run(["sh", str(ROOT / "install.sh"), "--check"], capture_output=True, text=True, timeout=120, stdin=subprocess.DEVNULL)
        self.assertNotIn("1. Compositors", r.stdout)

    def test_root_commands_wait_for_a_yes(self):
        text = (ROOT / "install.sh").read_text()
        self.assertLess(text.index('ask "Run them now with sudo? [y/N]"'), text.index("$c </dev/tty"))
        self.assertIn("(no one to ask: not run; run them yourself, then this installer again)", text)
        self.assertNotRegex(text, r"(?m)^\s*sudo ")                                # sudo is never run but through that question


if __name__ == "__main__":
    unittest.main()
