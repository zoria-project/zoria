"""Where the blocks of the bar stand (modules/bar/barLayout.js): a bar nobody touched is described as it always was, a block
taken out of its group and put back leaves the settings as they were, and the ends of the bar stop where they must."""
import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GROUPS = ["launcher", "workspaces", "media", "tasks", "load", "transient", "status", "tail"]
CHIPS = ["net", "bt", "vol", "mic", "bat", "kbd", "clip", "shot", "nite", "tray"]


def js(expression):
    text = (ROOT / "modules/bar/barLayout.js").read_text().replace(".pragma library", "")
    with tempfile.TemporaryDirectory(prefix="zoria-barlayout-") as d:
        f = Path(d) / "t.js"
        f.write_text(text + "\nconsole.log(JSON.stringify(" + expression + "))\n")
        return json.loads(subprocess.run(["node", str(f)], capture_output=True, text=True, check=True).stdout)


def moved(now, block, at):
    return js(f"moved({json.dumps(now)}, {json.dumps(block)}, {json.dumps(at)})")


NEW = {"barOrder": GROUPS, "barMiddle": [], "barStatusOrder": CHIPS}


@unittest.skipUnless(shutil.which("node"), "node is not here")
class Layout(unittest.TestCase):
    def test_the_names_are_the_shells(self):
        config = (ROOT / "config/Config.qml").read_text()
        self.assertIn(f"readonly property var barGroups: {json.dumps(GROUPS)}", config)
        self.assertIn(f"readonly property var barStatusChips: {json.dumps(CHIPS)}", config)
        self.assertEqual(js("groups"), GROUPS)
        self.assertEqual(js("members.status"), CHIPS)

    def test_a_block_out_of_its_group_and_back(self):
        out = moved(NEW, "clock", {"after": "launcher"})
        self.assertEqual(out["barOrder"], ["launcher", "@clock", "workspaces", "media", "tasks", "load", "transient", "status", "tail"])
        self.assertEqual(out["barStatusOrder"], CHIPS)
        self.assertEqual(moved(out, "clock", {"after": "control"}), NEW)

    def test_the_middle(self):
        out = moved(NEW, "clock", {"middle": 0})
        self.assertEqual((out["barOrder"], out["barMiddle"]), (GROUPS, ["clock"]))
        self.assertNotIn("clock", js(f"flat({json.dumps(out['barOrder'])}, {json.dumps(out['barMiddle'])}, [])"))
        out = moved(out, "vol", {"middle": 0})
        self.assertEqual((out["barMiddle"], out["barOrder"]), (["vol", "clock"], GROUPS))
        self.assertEqual(moved(moved(out, "vol", {"after": "bt"}), "clock", {"after": "control"}), NEW)

    def test_a_group_split_by_a_stranger(self):
        out = moved(NEW, "clock", {"before": "bat"})
        self.assertEqual(out["barOrder"], ["launcher", "workspaces", "media", "tasks", "load", "transient", "@net", "@bt", "@vol", "@mic", "@clock", "status", "tail"])
        self.assertEqual(moved(out, "clock", {"before": "session"}), NEW)

    def test_chips_change_places_inside_their_island(self):
        out = moved(NEW, "bat", {"before": "bt"})
        self.assertEqual((out["barOrder"], out["barStatusOrder"][:3]), (GROUPS, ["net", "bat", "bt"]))

    def test_every_move_keeps_every_block_once(self):
        got = js("""(() => { const all = [].concat(...groups.map(g => members[g])); let now = { barOrder: groups, barMiddle: [], barStatusOrder: members.status }, bad = 0, seed = 7
            const next = n => { seed = (seed * 1103515245 + 12345) % 2147483648; return seed % n }
            for (let i = 0; i < 3000; i++) {
                const b = all[next(all.length)], c = all[next(all.length)]
                if (b === c) continue
                const kind = next(5), at = kind === 0 ? { middle: next(4) } : kind < 3 ? { before: c } : { after: c }
                const inRow = flat(now.barOrder, now.barMiddle, now.barStatusOrder).indexOf(c) >= 0
                now = moved(now, b, at)
                const row = flat(now.barOrder, now.barMiddle, now.barStatusOrder), seen = row.concat(now.barMiddle)
                if (seen.length !== all.length || all.some(x => seen.indexOf(x) < 0)) bad++
                else if (kind && inRow && Math.abs(row.indexOf(b) - row.indexOf(c)) !== 1) bad++
            }
            return bad })()""")
        self.assertEqual(got, 0)

    def test_what_a_hand_written_list_may_hold(self):
        self.assertEqual(js('order(["tail", "nonsense", "@clock", "@clock", "@nothing", 5], [])'), GROUPS + ["@clock"])
        self.assertEqual(js('order(["tail", "@clock"], ["clock"])'), GROUPS, "in the middle, so not in the row")
        self.assertEqual(sorted(x for x in js("order(null, null)")), sorted(GROUPS))

    def test_how_long_it_is(self):
        self.assertEqual(js("span([0, 100], 1900, 700)"), {"from": 0, "to": 1900})
        self.assertEqual(js('span("x", 1900, 700)'), {"from": 0, "to": 1900})
        self.assertEqual(js("span([50, 51], 1000, 400)"), {"from": 305, "to": 705})
        self.assertEqual(js("span([95, 100], 1000, 400)"), {"from": 600, "to": 1000})
        self.assertEqual(js('pulled([0, 100], "from", 205, 1000, 400)'), [20.5, 100])
        self.assertEqual(js('pulled([20, 100], "to", 793, 1000, 400)'), [20, 80], "level with the other end")
        self.assertEqual(js('pulled([20, 80], "from", 900, 1000, 400)'), [40, 80], "never shorter than what it holds")
        self.assertEqual(js('pulled([20, 80], "from", 6, 1000, 400)'), [0, 80])

    def test_the_place_a_pointer_means(self):
        r = '[{name:"a",a:0,b:40},{name:"b",a:50,b:90},{name:"z",a:800,b:900}]'
        self.assertEqual(js(f"placeIn({r}, 10)"), {"index": 0, "before": "a"})
        self.assertEqual(js(f"placeIn({r}, 200)"), {"index": 2, "after": "b"})
        self.assertEqual(js(f"placeIn({r}, 700)"), {"index": 2, "before": "z"})
        self.assertEqual(js(f"placeIn({r}, 990)"), {"index": 3, "after": "z"})
        self.assertEqual(js("placeIn([], 5)"), {"index": 0})

    def test_pictures_side_by_side_are_read_like_words(self):
        area = '{x:6,y:6,w:60,h:900}'
        rects = '[{name:"launcher",x:6,y:10,w:60,h:30},{name:"net",x:6,y:50,w:30,h:30},{name:"bt",x:36,y:50,w:30,h:30},{name:"vol",x:6,y:82,w:30,h:30}]'
        read = js(f"{rects}.map(r => Object.assign({{name: r.name}}, read(r, {area})))")
        self.assertEqual([r["name"] for r in sorted(read, key=lambda r: r["a"])], ["launcher", "net", "bt", "vol"])
        self.assertEqual(read[1], {"name": "net", "a": 50, "b": 65})
        self.assertEqual(read[2], {"name": "bt", "a": 65, "b": 80})
        for x, y, says in ((10, 60, {"index": 1, "before": "net"}), (60, 60, {"index": 3, "after": "bt"}), (34, 60, {"index": 2, "after": "net"}), (36, 800, {"index": 4, "after": "vol"})):
            got = js(f"placeIn({rects}.map(r => Object.assign({{name: r.name}}, read(r, {area}))), readAt({rects}, {area}, {x}, {y}))")
            self.assertEqual(got["index"], says["index"], (x, y, got))


if __name__ == "__main__":
    unittest.main()
