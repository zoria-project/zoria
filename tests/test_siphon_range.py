"""SIPHON's FROM and TO (services/DownloadRange.js), run by node when it is there: the ways a time is written, the time a link carries."""
import json
import shutil
import subprocess
import unittest
from pathlib import Path

JS = (Path(__file__).resolve().parents[1] / "services/DownloadRange.js").read_text()


@unittest.skipUnless(shutil.which("node"), "node is not installed")
class Range(unittest.TestCase):
    def js(self, expr):
        return json.loads(subprocess.run(["node", "-e", JS + f"\nconsole.log(JSON.stringify({expr}))"], capture_output=True, text=True, check=True, timeout=20).stdout)

    def test_the_ways_a_time_is_written(self):
        self.assertEqual(self.js('["90", "1:30", "1m30s", "1m30", "90s", "1h2m3s", "1:02:03.5"].map(millis)'),
                         [90000, 90000, 90000, 90000, 90000, 3723000, 3723500])
        self.assertEqual(self.js('["m", "5x", "1:75", "", "-5"].map(millis)'), [-1] * 5)

    def test_a_range(self):
        self.assertEqual(self.js('parse("1:30", "2:45").section'), "*90-165")
        self.assertEqual(self.js('parse("1:30-2:45", "").section'), "*90-165")      # both in the first field
        self.assertEqual(self.js('parse("", "10").section'), "*0-10")
        self.assertEqual(self.js('parse("5", "").section'), "*5-inf")
        self.assertEqual(self.js('parse("5", "2").error'), "End must be after start")

    def test_the_time_a_link_carries(self):
        self.assertEqual(self.js('ofLink("https://a.example/x?si=a&t=1m30s")'), {"from": "01:30", "to": ""})
        self.assertEqual(self.js('ofLink("https://a.example/x?start=10&end=20")'), {"from": "00:10", "to": "00:20"})
        self.assertEqual(self.js('ofLink("https://a.example/v.mp4#t=10,20")'), {"from": "00:10", "to": "00:20"})
        self.assertEqual(self.js('["https://a.example/x", "https://a.example/?test=5", "https://a.example/?t=abc"].map(ofLink)'), [None] * 3)


if __name__ == "__main__":
    unittest.main()
