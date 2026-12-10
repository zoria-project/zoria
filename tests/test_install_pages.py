"""install.sh in a terminal asks in full-screen pages (tools/helper/tui.cpp; the user, 2026-12-10: "a nice TUI
installer"). Driven here through a pseudo-terminal with --plan, so nothing is installed: the keys pick things on each
page, and the plan printed at the end holds exactly what was picked. Leaving a page leaves everything as it was; asked
for plain lines (--plain) there are no pages."""
import fcntl
import os
import pty
import re
import select
import struct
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
    def drive(self, script, args=("--plan",), installed="quickshell wayfire", plain=False):
        """script: (text the page must show, the keys to press there) in order. Returns everything the terminal got."""
        env = dict(os.environ, REVISH_INSTALL_INSTALLED=installed, REVISH_INSTALL_GITHUB=str(ROOT / "tests/fixtures/github"),
                   REVISH_DMI="Some Laptop", TERM="xterm-256color", XDG_CACHE_HOME="/nonexistent/revish-test-cache")
        env.pop("REVISH_INSTALL_ANSWERS", None)
        pid, fd = pty.fork()
        if pid == 0:
            os.execvpe("sh", ["sh", str(ROOT / "install.sh"), *args], env)
        fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 36, 124, 0, 0))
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
            ("1 Compositors", " \r"),                        # the bar is on hyprland: pick it
            ("The look to start on", "\r"),                  # STANDARD is ticked already
            ("Optional software", "j \r"),                   # the second terminal: foot
            ("What ReviSH's own features use", "\r"),        # none
            ("Look at GitHub now", "j\r"),                   # Skip
        ])
        tail = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", buf[buf.rfind("The plan"):])
        self.assertIn("pacman -S --needed hyprland foot", tail)
        self.assertIn("the look: STANDARD", tail)
        self.assertIn("--plan: nothing was changed", tail)
        first = seen[0]
        self.assertIn("ReviSH", first)
        self.assertIn("installed", first)                    # wayfire is here already, and says so
        self.assertIn("experimental", first)                 # labwc
        self.assertIn("Space pick", first)
        self.assertIn("(●) STANDARD", seen[1])               # one look, the default marked
        self.assertIn("Terminals", seen[2])
        self.assertIn("File managers", seen[2])              # the kinds are headings of one page

    def test_leaving_a_page_changes_nothing(self):
        buf, _ = self.drive([("1 Compositors", "q")])
        self.assertIn("Nothing was changed.", buf)
        self.assertNotIn("The plan", buf)

    def test_plain_lines_when_asked(self):
        buf, _ = self.drive([("numbers from 1 to 3", "\x03")], args=("--plan", "--plain"), plain=True)
        self.assertNotIn("\x1b[?1049h", buf)                 # the other screen was never entered
        self.assertIn("1. Compositors", buf)


if __name__ == "__main__":
    unittest.main()
