"""RAVEN (ROADMAP 27; tools/apps/raven.cpp, bin/zoria-raven): two of them on this machine's loopback, each with a state
folder and an inbox of its own. They find each other, compare the same six digits the first time, send only what was
accepted, keep only what arrived whole, and never write outside the inbox or over a file. Nothing touches the network."""
import hashlib
import json
import os
import queue
import resource
import shutil
import signal
import socket
import ssl
import subprocess
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RAVEN = Path(os.environ.get("ZORIA_RAVEN_BIN") or ROOT / "bin/zoria-raven")      # another build of it (one with sanitizers), when asked


def free_port(kind=socket.SOCK_STREAM):
    with socket.socket(socket.AF_INET, kind) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Bird:
    def __init__(self, base, name, port, discover, limit=0):
        self.dir, self.state = base / name / "inbox", base / name / "state"
        self.p = subprocess.Popen([str(RAVEN), "serve", "--name", name, "--dir", str(self.dir), "--state", str(self.state), "--port", str(port),
                                   "--bind", "127.0.0.1", "--discover", f"127.255.255.255:{discover}"],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, bufsize=1,
                                  preexec_fn=(lambda: (signal.signal(signal.SIGXFSZ, signal.SIG_IGN), resource.setrlimit(resource.RLIMIT_FSIZE, (limit, limit)))) if limit else None,
                                  restore_signals=not limit)
        self.events, self.seen = queue.Queue(), []
        threading.Thread(target=self._read, daemon=True).start()
        self.hello = self.until("hello")

    def _read(self):
        for line in self.p.stdout:
            self.events.put(json.loads(line))

    def cmd(self, **c):
        self.p.stdin.write(json.dumps(c) + "\n")
        self.p.stdin.flush()

    def until(self, ev, timeout=20, **match):
        end = time.time() + timeout
        while True:
            e = self.events.get(timeout=max(0.1, end - time.time()))
            self.seen.append(e)
            if e["ev"] == ev and all(e.get(k) == v for k, v in match.items()):
                return e

    def nothing(self, ev, seconds=1.5):
        end = time.time() + seconds
        while time.time() < end:
            try:
                e = self.events.get(timeout=0.2)
            except queue.Empty:
                continue
            self.seen.append(e)
            if e["ev"] == ev:
                return False
        return True

    def close(self):
        if self.p.poll() is None:
            self.p.stdin.close()
            try:
                self.p.wait(5)
            except subprocess.TimeoutExpired:
                self.p.kill()
        self.p.stdout.close()


@unittest.skipUnless(shutil.which("openssl"), "openssl is not installed")
class Raven(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        r = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "raven"], capture_output=True, text=True)
        if r.returncode != 0 or not RAVEN.exists():
            raise unittest.SkipTest("bin/zoria-raven does not build here: " + r.stderr[-300:])

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.base = Path(self.tmp.name)
        self.discover = free_port(socket.SOCK_DGRAM)
        self.a = Bird(self.base, "alder", free_port(), self.discover)
        self.b = Bird(self.base, "birch", free_port(), self.discover)
        self.paper = self.base / "paper.txt"
        self.paper.write_bytes(b"the original\n" * 100000)            # 1.3 MB: more than one piece

    def tearDown(self):
        for bird in (self.a, self.b):
            bird.close()
        self.tmp.cleanup()

    def send(self, paths, first=False, answer="accept"):
        """A sends to B; `first`: they have not met, so A confirms the six digits first. Returns (confirm, offer)."""
        peer = next((e for e in self.a.seen if e["ev"] == "peer" and e["name"] == "birch"), None) or self.a.until("peer", name="birch")
        self.a.cmd(cmd="send", to=peer["id"], paths=[str(p) for p in paths])
        confirm = None
        if first:
            confirm = self.a.until("confirm")
            self.assertTrue(self.b.nothing("offer", 0.8))                   # nothing is offered before the sender is sure of the device
            self.a.cmd(cmd="proceed", id=confirm["id"])
        offer = self.b.until("offer")
        self.b.cmd(cmd=answer, id=offer["id"])
        return confirm, offer

    def test_each_has_an_identity_of_its_own_that_lasts(self):
        self.assertEqual(len(self.a.hello["fp"]), 64)
        self.assertNotEqual(self.a.hello["fp"], self.b.hello["fp"])
        again = json.loads(subprocess.run([str(RAVEN), "identity", "--state", str(self.a.state)], capture_output=True, text=True).stdout)
        self.assertEqual(again["fp"], self.a.hello["fp"])
        self.assertEqual(oct((self.a.state / "key.pem").stat().st_mode & 0o777), "0o600")

    def test_they_find_each_other_and_a_file_goes_across_after_both_agree(self):
        pa, pb = self.a.until("peer", name="birch"), self.b.until("peer", name="alder")
        self.assertEqual((pa["fp"], pa["port"], pa["known"]), (self.b.hello["fp"], self.b.hello["port"], False))
        self.assertEqual(pb["fp"], self.a.hello["fp"])
        confirm, offer = self.send([self.paper], first=True)
        self.assertEqual((confirm["fp"], offer["fp"]), (self.b.hello["fp"], self.a.hello["fp"]))
        self.assertEqual(confirm["code"], offer["code"])                    # the same six digits on both screens
        self.assertRegex(offer["code"], r"^\d{6}$")
        self.assertEqual((offer["from"], offer["known"], offer["files"]), ("alder", False, [{"name": "paper.txt", "size": self.paper.stat().st_size}]))
        done_in, done_out = self.b.until("done"), self.a.until("done")
        got = Path(done_in["paths"][0])
        self.assertEqual((got.parent, got.read_bytes() == self.paper.read_bytes(), done_out["way"]), (self.b.dir, True, "out"))
        self.assertFalse(list(self.b.dir.glob("*.part")))
        # met now: no six digits again, the offer says the device is known, and the name that is taken is not written over
        confirm, offer = self.send([self.paper])
        self.assertIsNone(confirm)
        self.assertTrue(offer["known"])
        self.assertEqual(Path(self.b.until("done")["paths"][0]).name, "paper (2).txt")

    def test_a_refusal_sends_nothing(self):
        self.send([self.paper], first=True, answer="refuse")
        self.assertIn("said no", self.a.until("error")["text"])
        self.assertFalse(self.b.dir.exists() and any(self.b.dir.iterdir()))

    DRIVE_A = "AAAAAAA-BBBBBBB-CCCCCCC-DDDDDDD-EEEEEEE-FFFFFFF-GGGGGGG-HHHHHHH"
    DRIVE_B = "ZZZZZZZ-YYYYYYY-XXXXXXX-WWWWWWW-VVVVVVV-UUUUUUU-TTTTTTT-SSSSSSS"

    def test_the_drive_ids_go_across_once_the_six_digits_were_compared(self):
        """RAVEN's drive: the two Syncthing ids carried over RAVEN's TLS, so no one types them. The first time, the
        same six digits on both sides first; between devices that know each other, at once both ways."""
        self.b.cmd(cmd="driveid", id=self.DRIVE_B)
        peer = self.a.until("peer", name="birch")
        self.a.cmd(cmd="drive", to=peer["id"], id=self.DRIVE_A)
        confirm = self.a.until("confirm")
        self.assertTrue(self.b.nothing("drive", 0.8))
        self.a.cmd(cmd="proceed", id=confirm["id"])
        offer = self.b.until("offer")
        self.assertEqual((offer["kind"], offer["code"], offer["known"]), ("drive", confirm["code"], False))
        self.assertTrue(self.a.nothing("drive", 0.8))               # nothing told before B says yes
        self.b.cmd(cmd="accept", id=offer["id"])
        got_b, got_a = self.b.until("drive"), self.a.until("drive")
        self.assertEqual((got_b["way"], got_b["name"], got_b["drive"], got_b["fp"]), ("in", "alder", self.DRIVE_A, self.a.hello["fp"]))
        self.assertEqual((got_a["way"], got_a["name"], got_a["drive"], got_a["fp"]), ("out", "birch", self.DRIVE_B, self.b.hello["fp"]))
        # known now: the other way round, no digits, no question
        peer_b = next((e for e in self.b.seen if e["ev"] == "peer" and e["name"] == "alder"), None) or self.b.until("peer", name="alder")
        self.b.cmd(cmd="drive", to=peer_b["id"], id=self.DRIVE_B)
        self.assertEqual(self.a.until("drive")["drive"], self.DRIVE_B)
        self.assertEqual(self.b.until("drive")["drive"], self.DRIVE_A)
        self.assertFalse(any(e["ev"] in ("confirm", "offer") for e in self.a.seen[self.a.seen.index(got_a):]))

    def test_a_drive_id_is_refused_or_not_told(self):
        peer = self.a.until("peer", name="birch")
        self.a.cmd(cmd="drive", to=peer["id"], id="not an id")      # the drive is off: nothing to tell
        self.assertIn("drive is off", self.a.until("error")["text"])
        self.a.cmd(cmd="drive", to=peer["id"], id=self.DRIVE_A)
        self.a.cmd(cmd="proceed", id=self.a.until("confirm")["id"])
        self.b.cmd(cmd="refuse", id=self.b.until("offer", kind="drive")["id"])
        self.assertIn("said no", self.a.until("error")["text"])
        self.assertTrue(self.b.nothing("drive", 0.5))
        # B's drive off: it still learns A's id, A hears none back
        self.a.cmd(cmd="drive", to=peer["id"], id=self.DRIVE_A)
        self.a.cmd(cmd="proceed", id=self.a.until("confirm")["id"])
        self.b.cmd(cmd="accept", id=self.b.until("offer", kind="drive")["id"])
        self.assertEqual(self.b.until("drive")["drive"], self.DRIVE_A)
        self.assertEqual(self.a.until("drive")["drive"], "")

    def test_an_impostor_at_a_known_address_gets_nothing(self):
        self.a.until("peer", name="birch")
        fake = json.dumps({"raven": 1, "id": "impostor", "name": "birch", "port": self.b.hello["port"], "fp": "00" * 32}).encode()
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
            s.sendto(fake, ("127.255.255.255", self.discover))
        self.a.until("peer", id="impostor")
        self.a.cmd(cmd="send", to="impostor", paths=[str(self.paper)])
        self.assertIn("fingerprint is not the expected one", self.a.until("error")["text"])
        self.assertTrue(self.b.nothing("offer", 1.0))

    def raw(self, header, parts):
        """Speak to B as a sender of one's own making (a certificate of its own): header, then each part as it is."""
        subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", "1", "-subj", "/CN=stranger",
                        "-keyout", str(self.base / "k.pem"), "-out", str(self.base / "c.pem")], check=True, capture_output=True)
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        ctx.check_hostname = False
        ctx.verify_mode = ssl.CERT_NONE
        ctx.load_cert_chain(self.base / "c.pem", self.base / "k.pem")
        s = ctx.wrap_socket(socket.create_connection(("127.0.0.1", self.b.hello["port"])))
        s.sendall((json.dumps(header) + "\n").encode())
        offer = self.b.until("offer")
        self.b.cmd(cmd="accept", id=offer["id"])
        self.assertTrue(json.loads(s.makefile().readline())["accept"])
        for part in parts:
            s.sendall(part)
        return s, offer

    def test_a_name_is_only_a_name(self):
        body = b"climbing\n"
        s, offer = self.raw({"v": 1, "from": "stranger", "files": [{"name": "../../../escape.txt", "size": len(body)}]},
                            [(json.dumps({"file": "../../../escape.txt", "size": len(body)}) + "\n").encode(), body,
                             (json.dumps({"sha256": hashlib.sha256(body).hexdigest()}) + "\n").encode()])
        self.assertEqual(offer["files"][0]["name"], "escape.txt")
        saved = Path(self.b.until("done")["paths"][0])
        self.assertEqual((saved.parent, saved.name, saved.read_bytes()), (self.b.dir, "escape.txt", body))
        self.assertFalse((self.base / "escape.txt").exists() or (self.base / "birch" / "escape.txt").exists())
        s.close()

    def test_only_what_was_offered_is_written(self):
        body = b"swapped\n"
        s, _ = self.raw({"v": 1, "from": "stranger", "files": [{"name": "shown.txt", "size": len(body)}]},
                        [(json.dumps({"file": "other/.bashrc", "size": len(body)}) + "\n").encode(), body])
        self.assertIn("had not offered", self.b.until("error")["text"])
        self.assertFalse(self.b.dir.exists() and any(self.b.dir.rglob("*")))
        s.close()
        body = b"deep\n"                                            # a folder offered with ".." in it: kept inside, flattened
        s, offer = self.raw({"v": 1, "from": "stranger", "files": [{"name": "Box/../../../../etc/x.txt", "size": len(body)}]},
                            [(json.dumps({"file": "Box/../../../../etc/x.txt", "size": len(body)}) + "\n").encode(), body,
                             (json.dumps({"sha256": hashlib.sha256(body).hexdigest()}) + "\n").encode()])
        self.assertEqual(offer["files"][0]["name"], "Box/etc/x.txt")
        saved = Path(self.b.until("done")["paths"][0])
        self.assertEqual(saved, self.b.dir / "Box/etc/x.txt")
        s.close()

    def test_a_folder_goes_across_whole_and_never_into_one_that_is_there(self):
        tree = self.base / "Photos"
        (tree / "2024/summer").mkdir(parents=True)
        (tree / "a.txt").write_text("a")
        (tree / "2024/summer/b.jpg").write_bytes(b"b" * 300000)
        (tree / ".hidden").write_text("h")
        (tree / "link").symlink_to(self.paper)                     # a link is not followed: what it points at stays here
        (tree / "empty").mkdir()
        _, offer = self.send([tree, self.paper], first=True)
        self.assertEqual(sorted(f["name"] for f in offer["files"]),
                         ["Photos/.hidden", "Photos/2024/summer/b.jpg", "Photos/a.txt", "paper.txt"])
        done = self.b.until("done")
        self.assertEqual(done["folders"], [str(self.b.dir / "Photos")])
        self.assertEqual((self.b.dir / "Photos/2024/summer/b.jpg").read_bytes(), b"b" * 300000)
        self.assertEqual((self.b.dir / "paper.txt").read_bytes(), self.paper.read_bytes())
        self.assertFalse((self.b.dir / "Photos/link").exists())
        self.send([tree])                                           # again: beside it, never mixed into it
        self.assertEqual(self.b.until("done")["folders"], [str(self.b.dir / "Photos (2)")])
        self.assertTrue((self.b.dir / "Photos (2)/a.txt").exists())

    def test_a_full_disk_is_said_and_nothing_is_kept(self):
        """The disk ends in the middle of a file (a limit on file size stands in for it): never "done" with a cut file."""
        self.b.close()
        self.b = Bird(self.base, "birch", free_port(), self.discover, limit=512 * 1024)
        self.a.until("peer", name="birch", port=self.b.hello["port"])
        self.send([self.paper], first=True)
        self.assertIn("disk full", self.b.until("error")["text"])
        self.assertTrue(self.b.nothing("done"))
        self.assertEqual([p for p in self.b.dir.rglob("*") if p.is_file()], [])

    def test_a_long_name_is_told_once(self):
        long = Bird(self.base, "c" * 90, free_port(), self.discover)
        try:
            self.a.until("peer", name="c" * 80)
            self.assertTrue(self.a.nothing("peer", 7))                      # it announces itself every 3 s
        finally:
            long.close()

    def test_what_arrives_damaged_or_too_long_is_not_kept(self):
        body = b"what was sent\n"
        s, _ = self.raw({"v": 1, "from": "stranger", "files": [{"name": "bad.txt", "size": len(body)}]},
                        [(json.dumps({"file": "bad.txt", "size": len(body)}) + "\n").encode(), body, (json.dumps({"sha256": "0" * 64}) + "\n").encode()])
        self.assertIn("arrived damaged", self.b.until("error")["text"])
        self.assertEqual(list(self.b.dir.iterdir()), [])
        s.close()
        s, _ = self.raw({"v": 1, "from": "stranger", "files": [{"name": "big.txt", "size": 4}]}, [(json.dumps({"file": "big.txt", "size": 4000}) + "\n").encode()])
        self.assertIn("more than it offered", self.b.until("error")["text"])
        self.assertEqual(list(self.b.dir.iterdir()), [])
        s.close()


if __name__ == "__main__":
    unittest.main()
