"""What a timer understands (services/Timers.qml, parseDuration and plus), run by node as it stands in the file."""
import json
import re
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(text, name):
    i = text.index(f"    function {name}(")
    return re.match(r"    function .*?\n    }\n", text[i:], re.S)[0]


@unittest.skipUnless(shutil.which("node"), "node is not here")
class Words(unittest.TestCase):
    def node(self, script):
        return json.loads(subprocess.run(["node", "-e", script], capture_output=True, text=True, check=True, timeout=20).stdout)

    def test_a_time_is_whole_or_it_is_none(self):
        body = function((ROOT / "services/Timers.qml").read_text(), "parseDuration")
        words = {"25m": 1500, "1h30m": 5400, "1h30": 5400, "90s": 90, "5:00": 300, "1:00:05": 3605, "10": 600, "1.5h": 5400, "2 h 5 min": 7500,
                 "5m tea": 0, "tea 5m": 0, "": 0, "soon": 0}
        got = self.node(body + f"console.log(JSON.stringify({json.dumps(list(words))}.map(w => parseDuration(w) / 1000)))")
        self.assertEqual(dict(zip(words, got)), words)

    def test_more_time_wakes_an_ended_one_and_less_never_goes_below_nothing(self):
        body = function((ROOT / "services/Timers.qml").read_text(), "plus")
        got = self.node("""let out = []; const mirror = { forward: () => false }, update = c => out.push(c);
            Date.now = () => 1000000;""" + body + """
            plus({ id: 1, paused: true, left: 60000, duration: 60000 }, -90000);
            plus({ id: 2, paused: false, endsAt: 400000, duration: 60000, done: true }, 60000);
            console.log(JSON.stringify(out))""")
        self.assertEqual([(c["id"], c["endsAt"], c["done"]) for c in got], [(2, 1060000, False)])


if __name__ == "__main__":
    unittest.main()
