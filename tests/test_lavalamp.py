"""Run the native renderer in a private terminal, including resize and Ctrl+C."""
import os
from pathlib import Path
import pty
import re
import select
import signal
import subprocess
import termios
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/revish-helper"


@unittest.skipUnless(HELPER.is_file(), "build revish-helper first")
class Lamp(unittest.TestCase):
    def test_colours(self):
        def frame(colour):
            return subprocess.check_output([HELPER, "lavalamp", colour, "12cdee", "--frame"], timeout=4)
        one = frame("face00")
        self.assertIn("▀".encode(), one)
        self.assertIn("▄".encode(), one)
        palette = set(re.findall(rb'\x1b\[(?:38|48);2;([0-9;]+)m', one))
        self.assertGreaterEqual(len(palette), 6)
        self.assertLessEqual(len(palette), 12)
        self.assertNotEqual(one, frame("ce55af"))

    def test_options(self):
        cmd = [HELPER, "lavalamp", "eeab51", "6f3ccc", "--frame"]
        def render(*args):
            return subprocess.check_output(cmd + list(args), timeout=3)
        palettes = "theme rose sunset lagoon violet mint ice ember honey mono bubblegum"
        modes = "classic bubbles drift pulse orbit"
        frames = {render("-p", p, "-m", m) for p in palettes.split() for m in modes.split()}
        self.assertEqual(len(frames), 55)
        self.assertEqual(render(), render("--preset", "theme", "--mode", "classic"))
        self.assertNotEqual(render(), render("--no-glow"))
        self.assertEqual(render("--wax", "#ff456c", "--glass", "844da0"), render("-p", "rose"))
        for size, rows in zip(("tiny","small","medium","large","57"), (9,15,24,36,57)):
            frame = render("--size", size)
            self.assertEqual(frame.count(b"\033[0m"), rows)
            lines = re.sub(rb"\x1b\[[0-9;]+[Hm]", b"", frame).decode()
            self.assertEqual(len(lines), rows * rows)
        for args in (["--fps","0"], ["--speed","nan"], ["--size","111"], ["--mode","oops"],
                     ["--preset","oops"], ["--wax",""], ["--glass","1234"], ["--speed"]):
            self.assertEqual(subprocess.run(cmd+args, capture_output=True, timeout=3).returncode, 2)

    def test_terminal(self):
        master, slave = pty.openpty()
        self.addCleanup(os.close, master)
        self.addCleanup(os.close, slave)
        termios.tcsetwinsize(slave, (18, 45))
        with subprocess.Popen([HELPER, "lavalamp", "eeab51", "6f3ccc"], stdout=slave) as child:
            def until(marker):
                output = b""
                end = time.monotonic() + 4
                while marker not in output and time.monotonic() < end:
                    if select.select([master], [], [], 0.3)[0]:
                        output += os.read(master, 65536)
                self.assertIn(marker, output, output[-100:])
            try:
                until(b"\033[?25l")
                until(b"\033[38;2;")
                termios.tcsetwinsize(slave, (31, 82))
                until(b"\033[2J")
                child.send_signal(signal.SIGINT)
                until(b"\033[?25h\033[?1049l")
                self.assertEqual(child.wait(timeout=2), 0)
            finally:
                if child.poll() is None:
                    child.kill()


if __name__ == "__main__":
    unittest.main()
