"""scripts/raven-sync.sh, RAVEN's drive (ROADMAP 27): two computers, each a copy of Syncthing of RAVEN's own in a
temporary home, on the loopback only (no announcing, no discovery, no relays: nothing reaches the network). A folder
shared by one is offered to the other, taken there, and kept the same both ways; what is deleted on one is kept in
the other's .stversions; a refused offer stays refused; the drive's own copy never looks at ~/.config/syncthing."""
import json
import os
import shutil
import socket
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "scripts/raven-sync.sh"


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


@unittest.skipUnless(shutil.which("syncthing") and shutil.which("jq") and shutil.which("curl"), "needs syncthing, jq and curl")
class TwoComputers(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.tmp = Path(cls.dir.name).resolve()
        cls.ports = {"a": free_port(), "b": free_port()}
        for who in cls.ports:
            (cls.tmp / who / "home").mkdir(parents=True)
        for who in cls.ports:
            out = cls.sync(who, "start")
            assert out == "ok started", out
        cls.id = {who: cls.sync(who, "id") for who in cls.ports}
        cls.sync("a", "pair", cls.id["b"], "bee", f"tcp://127.0.0.1:{cls.ports['b']}")
        cls.sync("b", "pair", cls.id["a"], "ay", f"tcp://127.0.0.1:{cls.ports['a']}")

    @classmethod
    def tearDownClass(cls):
        for who in cls.ports:
            cls.sync(who, "stop")
            pid = cls.tmp / who / "state/revish/raven-sync/pid"
            if pid.exists():                                        # never left running
                try:
                    os.kill(int(pid.read_text()), 9)
                except (ProcessLookupError, ValueError):
                    pass
        cls.dir.cleanup()

    @classmethod
    def sync(cls, who, *args, check=True):
        env = dict(os.environ, HOME=str(cls.tmp / who / "home"), XDG_STATE_HOME=str(cls.tmp / who / "state"),
                   XDG_CONFIG_HOME=str(cls.tmp / who / "config"), REVISH_SYNC_LISTEN=f"tcp://127.0.0.1:{cls.ports[who]}",
                   REVISH_SYNC_ANNOUNCE="false", REVISH_SYNC_WATCH_DELAY="1")
        env.pop("REVISH_SYNC_HOME", None)
        r = subprocess.run(["sh", str(SCRIPT), *map(str, args)], env=env, capture_output=True, text=True, timeout=60)
        return r.stdout.strip()

    def state(self, who):
        return json.loads(self.sync(who, "state"))

    def until(self, what, seconds=40):
        end = time.time() + seconds
        while time.time() < end:
            got = what()
            if got:
                return got
            time.sleep(0.3)
        self.fail("waited in vain")

    def home(self, who):
        return self.tmp / who / "home"

    def test_1_the_two_find_each_other_on_the_loopback_only(self):
        a = self.until(lambda: (s := self.state("a"))["devices"] and s["devices"][0]["connected"] and s)
        self.assertEqual(a["devices"][0]["name"], "bee")
        self.assertTrue(a["devices"][0]["address"].startswith("127.0.0.1:"))
        config = (self.tmp / "a/state/revish/raven-sync/config.xml").read_text()
        for off in ("<globalAnnounceEnabled>false", "<relaysEnabled>false", "<natEnabled>false", "<urAccepted>-1"):
            self.assertIn(off, config)
        self.assertFalse((self.home("a") / ".config/syncthing").exists())     # a Syncthing of your own is not touched
        self.assertFalse((self.home("a") / "Sync").exists())                  # and no default folder is made

    def test_2_a_shared_folder_is_offered_taken_and_kept_the_same_both_ways(self):
        docs = self.home("a") / "Docs"
        docs.mkdir()
        (docs / "x.txt").write_text("hello")
        out = self.sync("a", "share", docs, self.id["b"])
        self.assertTrue(out.startswith("ok shared "), out)
        fid = out.split()[-1]
        offer = self.until(lambda: [o for o in self.state("b")["offers"] if o["folder"] == fid])
        self.assertEqual((offer[0]["label"], offer[0]["device"]), ("Docs", self.id["a"]))
        there = self.home("b") / "RAVEN/Docs"
        self.assertEqual(self.sync("b", "accept", fid, self.id["a"]), f"ok accepted {fid} {there}")
        self.until(lambda: (there / "x.txt").exists() and (there / "x.txt").read_text() == "hello")
        (there / "from-b.txt").write_text("back")
        self.until(lambda: (docs / "from-b.txt").exists())
        (there / "x.txt").unlink()                                  # deleted on one: kept on the other, in .stversions
        self.until(lambda: not (docs / "x.txt").exists())
        self.assertEqual((docs / ".stversions/x.txt").read_text(), "hello")
        folder = self.until(lambda: [f for f in self.state("a")["folders"] if f["id"] == fid and f["state"] == "idle"])[0]
        self.assertEqual((folder["label"], folder["done"], folder["devices"]), ("Docs", 100, [self.id["b"]]))
        self.assertEqual(self.state("b")["offers"], [])

    def test_3_an_offer_refused_stays_refused_and_nothing_is_taken_into_a_full_folder(self):
        pics = self.home("a") / "Pics"
        pics.mkdir()
        (pics / "p.txt").write_text("p")
        fid = self.sync("a", "share", pics, self.id["b"]).split()[-1]
        self.until(lambda: [o for o in self.state("b")["offers"] if o["folder"] == fid])
        full = self.home("b") / "full"
        full.mkdir()
        (full / "mine.txt").write_text("mine")
        self.assertIn("has files in it already", self.sync("b", "accept", fid, self.id["a"], full))
        self.assertEqual(self.sync("b", "refuse", fid, self.id["a"]), "ok refused")
        self.sync("a", "stop")                                      # a reconnection offers it again: still refused
        self.sync("a", "start")
        self.until(lambda: (s := self.state("b"))["devices"] and s["devices"][0]["connected"])
        time.sleep(2)
        self.assertEqual([o for o in self.state("b")["offers"] if o["folder"] == fid], [])

    def test_4_what_is_refused_by_the_script_itself(self):
        self.assertIn("not your whole home", self.sync("a", "share", self.home("a")))
        self.assertIn("not a folder", self.sync("a", "share", self.home("a") / "nothing"))
        self.assertIn("not a device id", self.sync("a", "pair", "hello", "x"))
        self.assertIn("no such offer", self.sync("b", "accept", "zzzzz-zzzzz", self.id["a"]))
        docs = self.home("a") / "Again"
        docs.mkdir()
        self.sync("a", "share", docs)
        self.assertIn("already on the drive", self.sync("a", "share", docs))
        fid = [f["id"] for f in self.state("a")["folders"] if f["label"] == "Again"][0]
        self.assertEqual(self.sync("a", "unshare", fid), f"ok unshared {fid}")
        self.assertTrue(docs.is_dir())                              # its files stay


class Off(unittest.TestCase):
    def test_off_it_says_so_and_runs_nothing(self):
        with tempfile.TemporaryDirectory() as t:
            env = dict(os.environ, HOME=t, XDG_STATE_HOME=t + "/state")
            run = lambda *a: subprocess.run(["sh", str(SCRIPT), *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()
            if shutil.which("syncthing") and shutil.which("jq") and shutil.which("curl"):
                self.assertEqual(run("state"), '{"running":false}')
                self.assertEqual(run("share", t), "error: RAVEN's drive is off")
                self.assertEqual(run("id"), "error: RAVEN's drive has never been on")
            self.assertFalse(Path(t, "state/revish/raven-sync/pid").exists())


if __name__ == "__main__":
    unittest.main()
