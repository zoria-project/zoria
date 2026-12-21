"""The Anglossic Qabbala on GHOST's launcher card (PRESETS D55): modules/launcher/aq.js, run by node when it is there."""
import json
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
JS = (ROOT / "modules/launcher/aq.js").read_text().replace(".pragma library", "")


@unittest.skipUnless(shutil.which("node"), "node is not installed")
class Aq(unittest.TestCase):
    def run_js(self, expr):
        return json.loads(subprocess.run(["node", "-e", JS + f"\nconsole.log(JSON.stringify({expr}))"], capture_output=True, text=True, check=True, timeout=20).stdout)

    def test_the_sums(self):
        self.assertEqual(self.run_js('["ZORIA", "ghost", "Lemur", "A", "Z", "9", "", "—"].map(value)'), [114, 114, 114, 10, 35, 9, 0, 0])
        self.assertEqual(self.run_js('value("Żółć") === value("ZOLC")'), True)      # marks are taken off

    def test_the_line(self):
        table = 'index(["ZORIA", "GHOST", "LEMUR", "Steam", "MIDDEN", "Midden"])'
        self.assertEqual(self.run_js(f'line("ZORIA", {table})'), "114 = GHOST = LEMUR")
        self.assertEqual(self.run_js(f'line("ghost", {table})'), "114 = ZORIA = LEMUR")
        self.assertEqual(self.run_js(f'line("Steam", {table})'), "103 = MIDDEN")          # each name once, whatever its case
        self.assertEqual(self.run_js(f'line("Weles", {table})'), "109")                    # nobody else has it
        self.assertEqual(self.run_js(f'line("…", {table})'), "")


if __name__ == "__main__":
    unittest.main()
