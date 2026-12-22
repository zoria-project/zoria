"""What stays selected in the launcher when something is found late (modules/launcher/keep.js)."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RUN = shutil.which("qml6") or shutil.which("qml") or "/usr/lib/qt6/bin/qml"
WEB, PAGE = {"kind": "web", "name": "search", "words": True}, {"kind": "web", "name": "open"}
APP, FILE, LATE = {"kind": "app", "name": "Atlas", "uid": "app:Atlas"}, {"kind": "file", "name": "x", "path": "/a/x"}, {"kind": "file", "name": "x", "path": "/b/x"}
MARK = {"kind": "trawl", "name": "Moonstone", "page": {"url": "http://a/"}}
MORE3, MORE9 = {"kind": "more", "name": "3 more"}, {"kind": "more", "name": "9 more"}
# steps: [words, the list, the time, the row chosen by hand before it or None], and what is selected after each
CASES = [
    ([["n", [PAGE, WEB], 0, None], ["n", [FILE, PAGE, WEB], 40, None]], [0, 0]),                       # at once: the file is first
    ([["n", [PAGE, WEB], 0, None], ["n", [FILE, PAGE, WEB], 900, None]], [0, 1]),                      # late: Enter still opens the page
    ([["n", [PAGE, WEB], 0, None], ["n", [FILE, PAGE, WEB], 40, 1]], [0, 2]),                          # chosen by hand: it stays, however soon
    ([["n", [APP, FILE, WEB], 0, None], ["n", [APP, LATE, FILE, WEB], 900, 1]], [0, 2]),               # two of one name are told apart
    ([["n", [APP, MORE3, WEB], 0, None], ["n", [APP, FILE, MORE9, WEB], 900, 1]], [0, 2]),             # the count may change
    ([["n", [WEB], 0, None], ["n", [MARK, WEB], 450, None]], [0, 0]),                                  # a bookmark has longer
    ([["n", [WEB], 0, None], ["n", [MARK, WEB], 900, None]], [0, 1]),
    ([["n", [APP, FILE], 0, None], ["n", [APP], 900, 1]], [0, 0]),                                     # gone: the first
    ([["n", [APP, FILE], 0, None], ["no", [FILE, WEB], 900, 1]], [0, 0]),                              # other words: the first
    ([["n", [{"isMenuAction": True, "menuItem": {"label": "Log out"}}, {"raw": APP}], 0, None], ["n", [{"raw": FILE}, {"raw": APP}], 900, 1]], [0, 1]),
]


class Keep(unittest.TestCase):
    def test_place(self):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "t.qml").write_text(f'''import QtQml
import "{(ROOT / "modules/launcher/keep.js").as_uri()}" as Keep
QtObject {{ Component.onCompleted: {{
    const out = {json.dumps([c[0] for c in CASES])}.map(steps => {{
        const held = {{ q: "", at: 0, list: [] }}
        let row = 0
        return steps.map(s => row = Keep.place(held, s[0], s[1], s[3] === null ? row : s[3], 1000 + s[2]))
    }})
    console.log("OUT" + JSON.stringify(out)); Qt.quit() }} }}''')
            r = subprocess.run([RUN, f"{d}/t.qml"], env={"PATH": os.environ["PATH"], "HOME": d, "XDG_RUNTIME_DIR": d, "QT_QPA_PLATFORM": "offscreen", "QT_FORCE_STDERR_LOGGING": "1"}, capture_output=True, text=True, timeout=30)
        self.assertIn("OUT", r.stderr, r)
        self.assertEqual(json.loads(r.stderr.split("OUT", 1)[1].splitlines()[0]), [c[1] for c in CASES])


if __name__ == "__main__":
    unittest.main()
