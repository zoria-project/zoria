"""SCRIM: its scenes, its window (window.cpp) and its command line, off the screen, in a home of their own, with a stand-in
for the net. Drawing on a desktop needs one: tests/desktop.py does that in ZORIA's private session."""
import json
import os
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

from standin import PICTURE, Standin

ROOT = Path(__file__).resolve().parent.parent
TMP = tempfile.TemporaryDirectory(prefix="scrim-test-", ignore_cleanup_errors=True)
OUT = Path(TMP.name)
SCENES = sorted((ROOT / "scenes").iterdir())


def home(name):
    d = OUT / name
    (d / "run").mkdir(parents=True), (d / "run").chmod(0o700), (d / "Pictures/Wallpapers/hills").mkdir(parents=True)
    (d / "Pictures/Wallpapers/one.png").write_bytes(PICTURE), (d / "Pictures/Wallpapers/hills/two.png").write_bytes(PICTURE), (d / "Pictures/Wallpapers/notes.txt").write_text("no")
    return d, {"PATH": "/usr/bin:/bin", "HOME": str(d), "LANG": "C.UTF-8", "XDG_RUNTIME_DIR": f"{d}/run", "QT_QPA_PLATFORM": "offscreen", "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent",
               "SCRIM_SCENES": str(ROOT / "scenes")}


def setUpModule():
    jobs = [subprocess.Popen(["sh", str(ROOT / "build.sh"), str(OUT)], env={**os.environ, **m}, stdout=subprocess.DEVNULL) for m in ({}, {"MAIN": "tests/window.cpp"})]
    assert all([j.wait() == 0 for j in jobs])


def scrim(env, *a):
    return subprocess.run([OUT / "scrim", *map(str, a)], env=env, capture_output=True, text=True, timeout=60)


class Window(unittest.TestCase):
    def test_used_like_a_person_does(self):
        net = Standin()
        self.addCleanup(net.close)
        d, env = home("person")
        env["SCRIM_NET"] = net.url
        (d / ".local/share/zoria-set/presets").mkdir(parents=True), (d / ".local/share/zoria-set/presets/vesper-rose.png").write_bytes(PICTURE)
        if os.environ.get("SCRIM_PICTURES"):
            env["SCRIM_PICTURES"] = os.environ["SCRIM_PICTURES"]
        r = subprocess.run([OUT / "window"], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual((r.returncode, r.stdout), (0, "good\n"), r.stderr)
        for host, path, query, heads in net.asked:                     # nothing about the person goes along
            self.assertNotIn(str(d), path + query + json.dumps(heads))
            self.assertNotIn("Cookie", heads)
        self.assertIn("purity=100", next(q for h, _, q, _ in net.asked if h == "wallhaven.cc"))


class Scenes(unittest.TestCase):
    def test_each_draws_moves_and_has_its_still(self):
        _, env = home("scenes")
        self.assertEqual(len(SCENES), 3)
        for s in SCENES:
            with self.subTest(s.name):
                self.assertTrue((s / "still.png").stat().st_size > 10000)
                for i, t in enumerate((2, 2, 4)):
                    r = scrim(env, "--shot", s, OUT / f"{s.name}-{i}.png", t, 640, 360)
                    self.assertEqual(r.returncode, 0, r.stderr)
                a, b, c = ((OUT / f"{s.name}-{i}.png").read_bytes() for i in range(3))
                self.assertEqual(a, b)
                self.assertNotEqual(a, c)

    def test_a_bad_one_is_refused_with_a_word(self):
        _, env = home("bad")
        good = {"name": "x", "size": [64, 36], "shader": "s.frag", "still": "still.png"}
        for name, more, frag in (("syntax", {}, "void main() { nothing }"), ("outside", {"shader": "../../s.frag"}, "x"), ("huge", {"size": [99999, 99999]}, "x"), ("layer", {"layers": [{"file": "/etc/passwd", "at": [0, 0, 1, 1]}]}, "x")):
            d = OUT / f"scene-{name}"
            d.mkdir()
            (d / "scene.json").write_text(json.dumps({**good, **more})), (d / "s.frag").write_text(frag)
            r = scrim(env, "--check", d)
            self.assertEqual(r.returncode, 1, name)
            self.assertTrue(r.stderr.strip(), name)


class Commands(unittest.TestCase):
    def test_put_and_next(self):
        d, env = home("put")
        env["WAYLAND_DISPLAY"] = "none"
        now = d / ".local/state/scrim/now"
        one, two = d / "Pictures/Wallpapers/one.png", d / "Pictures/Wallpapers/hills/two.png"
        self.assertEqual(scrim(env, "--put", one).returncode, 0)
        self.assertEqual(now.read_text(), f"{one}\n")
        self.assertEqual(scrim(env, "--next", "--due").returncode, 0)
        self.assertEqual(now.read_text(), f"{one}\n")                  # not asked for by the settings
        self.assertEqual(scrim(env, "--next").returncode, 0)
        self.assertEqual(now.read_text(), f"{two}\n")
        conf = d / ".config/scrim/scrim.json"
        o = json.loads(conf.read_text())
        self.assertLess(abs(o["changed"] - time.time()), 60)
        conf.write_text(json.dumps({**o, "every": "day", "changed": time.time() - 90000, "newer": 1}))
        self.assertEqual(scrim(env, "--next", "--due").returncode, 0)
        self.assertEqual(now.read_text(), f"{one}\n")
        self.assertEqual(json.loads(conf.read_text())["newer"], 1)     # what another version wrote stays
        r = scrim(env, "--put", d / "Pictures/Wallpapers/notes.txt")
        self.assertEqual((r.returncode, now.read_text()), (1, f"{one}\n"))
        conf.write_text("{ broken")
        self.assertEqual(scrim(env, "--next").returncode, 0)
        self.assertTrue(list(conf.parent.glob("scrim.json.broken-*")))
        self.assertEqual(scrim(env, "--nonsense").returncode, 2)


if __name__ == "__main__":
    unittest.main()
