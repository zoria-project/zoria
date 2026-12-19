"""install.sh in a terminal asks in full-screen pages (tools/helper/tui.cpp; the user, 2026-12-10: "a nice TUI
installer"). Driven here through a pseudo-terminal with --plan, so nothing is installed: the keys pick things on each
page, and the plan printed at the end holds exactly what was picked. Leaving a page leaves everything as it was; asked
for plain lines (--plain) there are no pages."""
import fcntl
import os
import shutil
import pty
import re
import select
import struct
import tempfile
import termios
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def screen(buf, rows=36, cols=124):
    """The text of the last page drawn (the cursor addresses followed, the colours dropped)."""
    frame = buf[buf.rfind("\x1b[2J"):] if "\x1b[2J" in buf else buf
    grid = [[" "] * cols for _ in range(rows)]
    r = c = 0
    for m in re.finditer(r"\x1b\[(\d+);(\d+)H|\x1b\[[0-9;?]*[A-Za-z]|([^\x1b])", frame):
        if m.group(1):
            r, c = int(m.group(1)) - 1, int(m.group(2)) - 1
        elif m.group(3):
            if 0 <= r < rows and 0 <= c < cols:
                grid[r][c] = m.group(3)
            c += 1
    return "\n".join("".join(row).rstrip() for row in grid)


class Pages(unittest.TestCase):
    def drive(self, script, args=("--plan",), installed="quickshell wayfire", plain=False, command=None, size=(36, 124), mono=False, dmi="Some Laptop"):
        """script: (text the page must show, the keys to press there) in order. Returns everything the terminal got."""
        rcdir = tempfile.mkdtemp(prefix="zoria-rc-")                     # rc as if installed, whatever this computer has
        self.addCleanup(shutil.rmtree, rcdir, True)
        Path(rcdir, "rc").write_text("#!/bin/sh\n")
        Path(rcdir, "rc").chmod(0o755)
        env = dict(os.environ, ZORIA_INSTALL_INSTALLED=installed + " fuse3 fish mpv qt6-webengine bubblewrap cmake ninja gcc pkgconf qt6-shadertools spirv-tools wayland-protocols cli11 vulkan-headers git", ZORIA_INSTALL_GITHUB=str(ROOT / "tests/fixtures/github"),
                   ZORIA_DMI=dmi, TERM="xterm-256color", XDG_CACHE_HOME="/nonexistent/zoria-test-cache", PATH=f"{rcdir}:{os.environ['PATH']}",
                   ZORIA_BASE_CONFIG_HOME="/nonexistent/zoria-test-config", ZORIA_QS_PREFIX="/nonexistent/zoria-test-qs")     # what this computer kept of the parts plays no part
        env.pop("ZORIA_INSTALL_ANSWERS", None)
        env["NO_COLOR"] = "1" if mono else ""
        pid, fd = pty.fork()
        if pid == 0:
            cmd = command or ["sh", str(ROOT / "install.sh"), *args]
            os.execvpe(cmd[0], cmd, env)
        fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", *size, 0, 0))
        buf, seen = "", []

        def pump(until, timeout=60):
            nonlocal buf
            end = time.time() + timeout
            while time.time() < end:
                if until():
                    return True
                r, _, _ = select.select([fd], [], [], 0.2)
                if r:
                    try:
                        data = os.read(fd, 65536)
                    except OSError:
                        return until()
                    if not data:
                        return until()
                    buf += data.decode("utf8", "replace")
            return until()

        try:
            for want, keys in script:
                mark = len(buf)
                # a page: drawn since the last keys; plain lines: said since then
                ok = pump(lambda: want in buf[mark:] if plain else ("\x1b[2J" in buf[mark:] and want in screen(buf)))
                self.assertTrue(ok, f"no page showing {want!r}; the screen:\n{screen(buf)}")
                pump(lambda: False, timeout=0.4)             # the rest of the page arrives
                seen.append(screen(buf))
                for k in keys:
                    os.write(fd, k.encode())
                    time.sleep(0.12)
            pump(lambda: False, timeout=6)
        finally:
            try:
                os.kill(pid, 15)
            except OSError:
                pass
            os.waitpid(pid, 0)
            os.close(fd)
        return buf, seen

    def test_the_pages_lead_to_the_plan_of_what_was_picked(self):
        buf, seen = self.drive([
            ("Welcome to ZORIA", "\r"),                     # Start
            ("1 Compositors", " \r"),                        # the bar is on hyprland: pick it
            ("The look to start on", "\r"),                  # STANDARD is ticked already
            ("How the session starts", "\r"),               # the desktop is chosen already
            ("Optional software", "j \r"),                   # the second terminal: foot
            ("What ZORIA's own features use", "\r"),        # none
            ("How much of ZORIA", "j\r"),                   # part by part
            ("Parts of ZORIA", "j \r"),                      # rc (second, under the shells) switched
            ("Look at GitHub now", "j\r"),                   # Skip
        ])
        tail = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[buf.rfind("The plan"):])
        self.assertIn("pacman -S --needed hyprland foot", tail)
        self.assertIn("the look: STANDARD", tail)
        self.assertIn("left out: rc", tail)
        self.assertRegex(tail, r"interface\s+the desktop")
        self.assertIn("--plan: nothing was changed", tail)
        self.assertIn("can try anything", seen[0])
        self.assertIn("--uninstall", seen[0])
        self.assertIn("(●) ZORIA full", seen[6])          # full unless something was left out before
        self.assertIn("ZORIA minimal", seen[6])
        self.assertIn("Your shell", seen[7])
        self.assertIn("fish", seen[7])
        first = seen[1]
        self.assertIn("ZORIA", first)
        self.assertIn("installed", first)                    # wayfire is here already, and says so
        self.assertNotIn("labwc", first)                    # dropped on 2026-12-16
        self.assertIn("Space pick", first)
        self.assertIn("(●) STANDARD", seen[2])               # one look, the default marked
        self.assertIn("Inter", seen[2])
        self.assertIn("\x1b[48;2;240;138;36m", buf)     # STANDARD accent
        self.assertIn("(●) The desktop", seen[3])            # the interface: the desktop unless this is a Steam Deck
        self.assertIn("( ) CART first", seen[3])
        self.assertIn("Interface", seen[3])                  # the step has its chip
        self.assertIn("Terminals", seen[4])
        self.assertIn("File managers", seen[4])              # the kinds are headings of one page

    def test_a_steam_deck_starts_on_cart_unless_told_otherwise(self):
        script = [("Welcome to ZORIA", "\r"), ("1 Compositors", "\r"), ("The look to start on", "\r"),
                  ("How the session starts", "\r"), ("Optional software", "\r"), ("What ZORIA's own features use", "\r"),
                  ("How much of ZORIA", "\r"), ("Look at GitHub now", "j\r")]
        buf, seen = self.drive(script, dmi="Valve Jupiter 1")
        self.assertIn("(●) CART first", seen[3])            # suggested on a Steam Deck
        self.assertIn("Steam Deck or a Steam Machine", seen[3])
        tail = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[buf.rfind("The plan"):])
        self.assertRegex(tail, r"interface\s+CART first")
        self.assertRegex(tail, r"pad wake\s+a USB gamepad may wake the computer: /etc/udev/rules.d/70-zoria-pad-wake.rules")   # ROADMAP 187
        script[3] = ("How the session starts", "k\r")        # the desktop picked instead
        buf, _ = self.drive(script, dmi="Valve Jupiter 1")
        tail = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[buf.rfind("The plan"):])
        self.assertRegex(tail, r"interface\s+the desktop")
        self.assertNotIn("pad wake", tail)

    def test_review_wraps_and_scrolls_without_changing_action(self):
        with tempfile.TemporaryDirectory() as temp:
            spec = Path(temp) / "plan"
            spec.write_text("T\t" + "łąka" * 22 + "\nT\tLast package\nI\tgo\tContinue\nI\tcancel\tCancel\n")
            cmd = [str(ROOT / "bin/zoria-helper"), "tui", "--mode", "confirm",
                   "--title", "Review", "--input", str(spec)]
            buf, seen = self.drive([("PgUp/PgDn", ["\x1b[6~"]), ("Last package", "q")],
                                   command=cmd, size=(16, 62), mono=True)
            self.assertNotIn("\x1b[38;2;", buf)
            self.assertNotIn("�", buf)
            self.assertTrue(all("▸ Continue" in page for page in seen))

    def test_tiny_window_cannot_confirm_blindly(self):
        with tempfile.TemporaryDirectory() as temp:
            spec = Path(temp) / "plan"
            spec.write_text("I\tgo\tContinue\n")
            cmd = [str(ROOT / "bin/zoria-helper"), "tui", "--mode", "confirm", "--input", str(spec)]
            buf, _ = self.drive([("too small", "\rq")], command=cmd, size=(14, 58))
            self.assertNotIn("\x1b[?1049lgo", buf)

    def test_login_theme_reaches_confirmation_without_installing(self):
        buf, seen = self.drive([
            ("Welcome to ZORIA", "\r"),
            ("1 Compositors", "\r"),
            ("The look to start on", "\r"),
            ("How the session starts", "\r"),
            ("Optional software", "G"),
            ("ZORIA SDDM theme", " \r"),
            ("What ZORIA's own features use", "\r"),
            ("How much of ZORIA", "\r"),
            ("Look at GitHub now", "j\r"),
            ("The plan", "q"),
        ], args=(), installed="quickshell wayfire sddm")
        self.assertIn("SDDM theme ZORIA · STANDARD", seen[-1])
        self.assertIn("Nothing was changed.", buf)

    def test_leaving_a_page_changes_nothing(self):
        buf, _ = self.drive([("Welcome to ZORIA", "\r"), ("1 Compositors", "q")])
        self.assertIn("Nothing was changed.", buf)
        self.assertNotIn("The plan", buf)

    def test_plain_lines_when_asked(self):
        buf, _ = self.drive([("numbers from 1 to 2", "\x03")], args=("--plan", "--plain"), plain=True)
        self.assertNotIn("\x1b[?1049h", buf)                 # the other screen was never entered
        self.assertIn("1. Compositors", buf)


if __name__ == "__main__":
    unittest.main()
