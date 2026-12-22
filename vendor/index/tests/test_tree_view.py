"""The Tree view (Ctrl+4, src/spacetree.hpp): a folder's contents come out beside it, the heaviest first; a drop on a folder moves things there, beside one it does nothing; a folder of hundreds shows its
heaviest and "N more"; places that are no folder show as the list. The real window, offscreen, in a home of its own."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_files_queue import FILES, ROOT  # noqa: E402


def setUpModule():
    if not os.environ.get("INDEX_BUILT"):
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


class TreeView(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="index-tree-"))
        self.home = self.tmp / "home/things"
        for name, kb in (("Projects/zoria/shell.qml", 40), ("Projects/zoria/tools/nox.cpp", 30), ("Projects/notes.md", 4),
                         ("Pictures/hare.png", 600), ("Pictures/gate.png", 200), ("Music/tram.ogg", 1500), ("list.txt", 1)):
            f = self.home / name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(os.urandom(kb * 1024))
        self.env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=str(self.tmp / "home"), XDG_CONFIG_HOME=str(self.tmp / "config"),
                        XDG_CACHE_HOME=str(self.tmp / "cache"), XDG_DATA_HOME=str(self.tmp / "data"), XDG_STATE_HOME=str(self.tmp / "state"),
                        XDG_RUNTIME_DIR=str(self.tmp), ZORIA_FILES_ROOT=str(self.tmp / "none"), ZORIA_FILES_DRIVES="")

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def index(self, *args, at=None):
        r = subprocess.run([str(FILES), str(at or self.home), "--view", "tree", *args], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)

    def nodes(self, state):
        return {n["path"].removeprefix(str(self.home)).lstrip("/"): n for n in state["tree"]["nodes"]}

    def test_the_heaviest_first(self):
        s = self.index("--open-in-tree", "Pictures", "--dump-json")
        self.assertEqual(s["view"], "tree")
        n = self.nodes(s)
        top = [k for k in n if k and "/" not in k]
        self.assertEqual(top, ["Music", "Pictures", "Projects", "list.txt"])
        self.assertGreaterEqual(n["Music"]["size"], 1500 * 1024)
        self.assertEqual([k for k in n if k.startswith("Pictures/")], ["Pictures/hare.png", "Pictures/gate.png"])
        self.assertGreater(n["Pictures/hare.png"]["box"][0], n["Pictures"]["box"][0] + n["Pictures"]["box"][2])     # one column on
        self.assertNotIn("Projects/zoria", n)
        boxes = [v["box"] for v in n.values()]
        for i, a in enumerate(boxes):                             # nothing lies on anything
            for b in boxes[i + 1:]:
                self.assertFalse(a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3], (a, b))

    def test_pictures_show_themselves_and_the_rest_is_plain(self):
        from PIL import Image
        for name, size in (("wide.png", (900, 300)), ("tall.jpg", (200, 800)), ("tiny.png", (20, 10))):
            Image.new("RGB", size, (200, 60, 40)).save(self.home / "Pictures" / name)
        shot = self.tmp / "tree.png"
        n = self.nodes(self.index("--open-in-tree", "Pictures", "--dump-json"))
        plain = n["list.txt"]["box"][3]
        for name in ("wide.png", "tall.jpg", "tiny.png"):
            self.assertTrue(n["Pictures/" + name]["picture"], name)
            self.assertGreater(n["Pictures/" + name]["box"][3], plain * 3)
        for name in ("Pictures/gate.png", "Pictures", "list.txt"):          # gate.png is no picture inside: a branch like any other
            self.assertEqual((n[name]["picture"], n[name]["box"][3]), (False, plain), name)
        boxes = sorted((v["box"] for v in n.values()), key=lambda b: (b[0], b[1]))
        for a, b in zip(boxes, boxes[1:]):
            self.assertTrue(a[0] != b[0] or a[1] + a[3] <= b[1], (a, b))
        for p in (self.home / "Pictures").glob("*.png"):
            if p.name != "wide.png":
                p.unlink()
        (self.home / "Pictures/tall.jpg").unlink()
        r = subprocess.run([str(FILES), str(self.home), "--view", "tree", "--open-in-tree", "Pictures", "--shot", str(shot)], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        red = sum(1 for c in Image.open(shot).convert("RGB").getdata() if abs(c[0] - 200) < 12 and abs(c[1] - 60) < 12 and abs(c[2] - 40) < 12)
        self.assertGreater(red, 180 * 50)                                   # as wide as its branch

    def test_deeper_and_deeper(self):
        n = self.nodes(self.index("--open-in-tree", "Projects", "Projects/zoria", "Projects/zoria/tools", "--dump-json"))
        self.assertIn("Projects/zoria/tools/nox.cpp", n)
        self.assertEqual(len({n[k]["box"][0] for k in ("Projects", "Projects/zoria", "Projects/zoria/tools", "Projects/zoria/tools/nox.cpp")}), 4)

    def test_a_drop_on_a_branch_moves_and_beside_one_does_not(self):
        o = self.index("--open-in-tree", "Projects", "Pictures", "--drop-for-test", "Projects/zoria", "none", str(self.home / "Pictures/gate.png"))
        self.assertEqual((o["offered"], o["did"]), ("move", "move"))
        self.assertTrue((self.home / "Projects/zoria/gate.png").exists())
        self.assertFalse((self.home / "Pictures/gate.png").exists())
        o = self.index("--open-in-tree", "Projects", "--drop-for-test", "", "none", str(self.home / "Projects/notes.md"))
        self.assertTrue((self.home / "Projects/notes.md").exists())
        self.assertFalse((self.home / "notes.md").exists())
        self.assertIn("Let go on a folder", o["state"]["status"])
        self.index("--open-in-tree", "Projects", "--drop-for-test", "Projects", "ctrl", str(self.home / "list.txt"))       # Ctrl copies
        self.assertTrue((self.home / "list.txt").exists() and (self.home / "Projects/list.txt").exists())

    def test_actions_work_on_what_is_chosen_deep_in_the_tree(self):
        self.index("--open-in-tree", "Pictures", "--action", "trash", str(self.home / "Pictures/hare.png"))
        self.assertFalse((self.home / "Pictures/hare.png").exists())
        self.assertTrue((self.home / "Pictures/gate.png").exists())

    def test_a_folder_chosen_with_a_file_in_it_goes_once(self):
        o = self.index("--open-in-tree", "Pictures", "--action", "trash", str(self.home / "Pictures/hare.png"), str(self.home / "Pictures"), str(self.home / "list.txt"))
        self.assertEqual(sorted(p.name for p in self.home.iterdir()), ["Music", "Projects"])
        self.assertEqual(sorted(p.name for p in (self.tmp / "data/Trash/files").iterdir()), ["Pictures", "list.txt"])

    def test_a_folder_of_hundreds_is_a_branch_not_a_wall(self):
        many = self.home / "many"
        many.mkdir()
        for i in range(260):
            (many / f"f{i:03}").write_bytes(b"x" * (200_000 if i == 77 else 10))
        s = self.index("--open-in-tree", "many", "--dump-json")
        inside = [n for n in s["tree"]["nodes"] if n["path"].startswith(str(many) + "/")]
        self.assertEqual(len(inside), 25)
        self.assertEqual(inside[0]["name"], "f077")
        self.assertEqual((inside[-1]["rest"], inside[-1]["name"]), (236, "236 more"))

    def test_links_are_not_weighed_twice_and_never_followed_round(self):
        (self.home / "Projects/round").symlink_to(self.home)
        os.link(self.home / "Music/tram.ogg", self.home / "Music/again.ogg")
        n = self.nodes(self.index("--open-in-tree", "Projects", "--dump-json"))
        self.assertLess(n["Music"]["size"], 2000 * 1024)
        self.assertEqual(n["Projects/round"]["size"], 0)
        self.assertLess(n["Projects"]["size"], 200 * 1024)

    def test_the_trash_shows_as_the_list_and_the_view_is_remembered(self):
        s = self.index("--dump-json", at="trash:///")
        self.assertEqual(s["tree"], {})
        self.index("--choose-view", "tree", "--dump-json")
        r = subprocess.run([str(FILES), str(self.home), "--dump-json"], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(json.loads(r.stdout)["view"], "tree")


if __name__ == "__main__":
    unittest.main()
