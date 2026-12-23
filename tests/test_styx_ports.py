"""STYX ports and reads that wait (ROADMAP open work 6.2, 6.3).

A program opens styx/port/<name> and each read gives one message, in the fields of a 9P plumb message:
src, dst, wdir, type, attributes, ndata, data. While nobody reads a port, the rule's action runs as before.
`events`, win/<id>/event and the ports wait for something to happen; Ctrl+C and the daemon's end wake them.

ZORIAFS_BIN picks the binary (default bin/zoriafs), so a build can be tried before it replaces the checkout's.
"""
import errno
import json
import os
import signal
import subprocess
import tempfile
import threading
import time
import unittest
from pathlib import Path

import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_zoriafs import ROOT, can_mount_fuse, read_event  # noqa: E402

BIN = Path(os.environ.get("ZORIAFS_BIN") or ROOT / "bin/zoriafs")


def ensure_built():
    if not BIN.is_file() and "ZORIAFS_BIN" not in os.environ:
        subprocess.run(["sh", str(ROOT / "scripts/build-fs.sh")], check=True)


def parse_message(raw: bytes):
    src, dst, wdir, typ, attrs, ndata, rest = raw.split(b"\n", 6)
    assert int(ndata) == len(rest), (ndata, rest)
    words = {}
    for w in attrs.decode().split(" "):
        if "=" in w:
            k, v = w.split("=", 1)
            words[k] = v
    return {"src": src.decode(), "dst": dst.decode(), "wdir": wdir.decode(), "type": typ.decode(),
            "attr": words, "data": rest.decode()}


class Waiter:
    """A read in a thread of its own, so a test can see whether it waits."""

    def __init__(self, path, flags=os.O_RDONLY, size=65536):
        self.fd = os.open(path, flags)
        self.size = size
        self.result = None
        self.error = None
        self.done = threading.Event()

    def read(self):
        def run():
            try:
                self.result = os.read(self.fd, self.size)
            except OSError as e:
                self.error = e
            self.done.set()
        self.done.clear()
        threading.Thread(target=run, daemon=True).start()
        return self

    def wait(self, timeout=3.0):
        return self.done.wait(timeout)

    def close(self):
        try:
            os.close(self.fd)
        except OSError:
            pass


@unittest.skipUnless(can_mount_fuse(), "needs /dev/fuse and fusermount3")
class StyxPortsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        ensure_built()
        # a shell starts what it runs in the background (`&`) with Ctrl+C ignored, and the readers here inherit that: a
        # `cat` told to stop then waited for good. With a handler of Python's own, what is started gets the usual one.
        signal.signal(signal.SIGINT, signal.default_int_handler)

    def setUp(self):
        self.td = tempfile.TemporaryDirectory()
        self.base = Path(self.td.name)
        self.mnt = self.base / "mnt"
        self.rules = self.base / "styx.rules"
        self.waiters = []
        self.proc = subprocess.Popen(
            [str(BIN), "serve", "--mount", str(self.mnt), "--drop-dir", str(self.base / "drop"),
             "--rules", str(self.rules), "--exit-on-eof"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        ev = read_event(self.proc, timeout=5.0)
        if not ev or ev.get("ev") != "ready":
            self.proc.kill()
            err = self.proc.stderr.read()
            if "fuse_mount" in err or "Permission denied" in err or "Operation not permitted" in err:
                self.skipTest(f"FUSE mount blocked here: {err.strip()}")
            self.fail(f"zoriafs did not become ready: {ev} {err}")
        self.state(workspace=1, windows=[
            {"id": "1", "app": "foot", "title": "fish", "ws": 1, "geom": "0 0 800 600", "focused": True},
            {"id": "2", "app": "firefox", "title": "Plan", "ws": 1, "geom": "0 0 900 700", "focused": False}])

    def tearDown(self):
        for w in self.waiters:
            w.close()
        try:
            if self.proc.poll() is None:
                self.proc.stdin.write('{"cmd":"quit"}\n')
                self.proc.stdin.flush()
                self.proc.wait(timeout=5)
        except Exception:
            self.proc.kill()
            self.proc.wait(timeout=3)
        for s in (self.proc.stdin, self.proc.stdout, self.proc.stderr):
            try:
                s.close()
            except Exception:
                pass
        subprocess.run(["fusermount3", "-uz", str(self.mnt)], stderr=subprocess.DEVNULL)
        self.td.cleanup()

    def state(self, **kw):
        self.proc.stdin.write(json.dumps({"cmd": "state", **kw}) + "\n")
        self.proc.stdin.flush()
        time.sleep(0.1)

    def waiter(self, rel, **kw):
        w = Waiter(self.mnt / rel, **kw)
        self.waiters.append(w)
        return w

    def plumb(self, line, cwd=None):
        subprocess.run(["sh", "-c", 'printf "%s\\n" "$1" > "$2"', "sh", line, str(self.mnt / "styx/send")],
                       check=True, cwd=cwd)

    def plumb_event(self):
        while True:
            ev = read_event(self.proc)
            self.assertIsNotNone(ev, "no plumb event")
            if ev.get("ev") == "plumb":
                return ev

    # ---------------------------------------------------------------- 6.2 ports
    def test_the_tree_has_ports_edit_web_image_and_those_rules_name(self):
        self.assertEqual(sorted(os.listdir(self.mnt / "styx")), ["index", "port", "send"])
        self.assertEqual(sorted(os.listdir(self.mnt / "styx/port")), ["edit", "image", "web"])
        (self.mnt / "styx.rules").write_text(
            "kind=text match=^mail: verb=default -> port:mail\n"
            "kind=file match=\\.pdf$ verb=default port=docs -> quicklook:open\n")
        self.assertEqual(sorted(os.listdir(self.mnt / "styx/port")), ["docs", "edit", "image", "mail", "web"])
        with self.assertRaises(FileNotFoundError):
            open(self.mnt / "styx/port/nothere")
        with self.assertRaises(PermissionError):
            open(self.mnt / "styx/port/edit", "w")
        self.assertIn("edit\t0\t0\n", (self.mnt / "styx/index").read_text())

    def test_a_reader_of_edit_gets_the_message_and_the_action_does_not_run(self):
        w = self.waiter("styx/port/edit").read()
        self.assertFalse(w.wait(0.4), "a port with nothing sent waits")
        self.assertIn("edit\t1\t0\n", (self.mnt / "styx/index").read_text())
        self.plumb("/etc/hosts:3")
        self.assertTrue(w.wait(), "the message came")
        m = parse_message(w.result)
        self.assertEqual((m["src"], m["dst"], m["wdir"], m["type"], m["data"]), ("sh", "edit", os.getcwd(), "text", "/etc/hosts"))
        self.assertEqual(m["attr"], {"kind": "file", "verb": "default", "action": "weles:open", "addr": "3"})
        ev = self.plumb_event()
        self.assertEqual((ev["action"], ev["port"], ev["delivered"], ev["fallback"]), ("port:edit", "edit", 1, "weles:open"))
        self.assertIn("\tport:edit\t/etc/hosts:3", (self.mnt / "styx.log").read_text())
        self.assertIn("edit\t1\t1\n", (self.mnt / "styx/index").read_text())

    def test_without_a_reader_the_fixed_action_runs(self):
        self.plumb("/etc/hosts:3")
        ev = self.plumb_event()
        self.assertEqual((ev["matched"], ev["action"], ev["port"], ev["delivered"]), (True, "weles:open", "edit", 0))
        self.plumb("https://example.org/x")
        self.assertEqual(self.plumb_event()["action"], "open:url")
        # a reader that came and went leaves no port open behind it
        w = self.waiter("styx/port/web")
        w.close()
        self.plumb("https://example.org/y")
        self.assertEqual(self.plumb_event()["action"], "open:url")

    def test_web_and_image_ports_and_every_reader_gets_a_copy(self):
        img = self.base / "cat.png"
        img.write_bytes(b"\x89PNG")
        a, b = self.waiter("styx/port/image").read(), self.waiter("styx/port/image").read()
        web = self.waiter("styx/port/web").read()
        self.plumb(str(img))
        self.plumb("https://example.org/a b")
        self.assertTrue(a.wait() and b.wait() and web.wait())
        self.assertEqual(a.result, b.result)
        self.assertEqual(parse_message(a.result)["data"], str(img))
        self.assertEqual(parse_message(a.result)["attr"]["action"], "quicklook:open")
        m = parse_message(web.result)
        self.assertEqual((m["dst"], m["attr"]["kind"], m["data"]), ("web", "url", "https://example.org/a b"))

    def test_messages_queue_one_a_read_in_order(self):
        w = self.waiter("styx/port/web")
        for n in range(3):
            self.plumb(f"https://example.org/{n}")
        got = [parse_message(w.read().wait() and w.result)["data"] for _ in range(3)]
        self.assertEqual(got, [f"https://example.org/{n}" for n in range(3)])

    def test_a_rule_names_a_port_and_a_port_only_rule_has_no_fallback(self):
        (self.mnt / "styx.rules").write_text(
            "kind=text match=^mail: verb=default -> port:mail\n"
            "kind=file match=\\.pdf$ verb=default port=docs -> quicklook:open\n")
        self.plumb("mail:hello there")
        ev = self.plumb_event()
        self.assertEqual((ev["action"], ev["delivered"]), ("port:mail", 0))
        self.assertIn("port:mail (no reader)", (self.mnt / "styx.log").read_text())
        mail = self.waiter("styx/port/mail").read()
        self.plumb("mail:hello again")
        self.assertTrue(mail.wait())
        self.assertEqual(parse_message(mail.result)["data"], "mail:hello again")
        self.assertNotIn("action", parse_message(mail.result)["attr"])
        self.plumb("/tmp/report.pdf")
        self.assertEqual(self.plumb_event()["action"], "port:mail")   # the event of the second mail, delivered
        ev = self.plumb_event()
        self.assertEqual((ev["action"], ev["port"]), ("quicklook:open", "docs"))

    def test_json_gives_src_dst_wdir_and_attributes(self):
        w = self.waiter("styx/port/edit").read()
        msg = {"target": "https://example.org", "src": "mytool", "dst": "edit", "wdir": "/srv",
               "attr": {"note": "two words", "n": "1"}}
        (self.mnt / "styx/send").write_text(json.dumps(msg) + "\n")
        self.assertTrue(w.wait())
        m = parse_message(w.result)
        self.assertEqual((m["src"], m["dst"], m["wdir"], m["data"]), ("mytool", "edit", "/srv", "https://example.org"))
        self.assertEqual((m["attr"]["kind"], m["attr"]["action"], m["attr"]["n"]), ("url", "open:url", "1"))
        self.assertIn("note='two words'", w.result.decode())

    def test_a_relative_name_is_the_senders_folder(self):
        work = self.base / "work"
        work.mkdir()
        (work / "notes.txt").write_text("a\nb\n")
        w = self.waiter("styx/port/edit").read()
        self.plumb("notes.txt:2", cwd=work)
        self.assertTrue(w.wait())
        m = parse_message(w.result)
        self.assertEqual((m["wdir"], m["data"], m["attr"]["addr"]), (str(work), str(work / "notes.txt"), "2"))

    def test_a_selection_goes_to_a_port_and_a_port_nobody_reads_fails_the_close(self):
        w = self.waiter("styx/port/web").read()
        (self.mnt / "selection").write_text("https://example.org/sel")
        self.assertTrue(w.wait())
        self.assertEqual(parse_message(w.result)["data"], "https://example.org/sel")
        self.assertNotIn("sel", (self.mnt / "styx.log").read_text())
        (self.mnt / "styx.rules").write_text("kind=text match=^mail: verb=default -> port:mail\n")
        with self.assertRaises(OSError) as e:
            (self.mnt / "selection").write_text("mail:x")
        self.assertEqual(e.exception.errno, errno.EPIPE)

    def test_a_rule_is_in_force_once_its_file_is_closed(self):
        """The rules were applied after close(2) had returned: a text sent at once met the old ones (2026-12-22)."""
        for n in range(150):
            (self.mnt / "styx.rules").write_text(f"kind=text match=^r{n}: verb=default -> port:nobody\n")
            with self.assertRaises(OSError, msg=f"round {n}"):
                (self.mnt / "selection").write_text(f"r{n}:x")

    def test_rules_written_by_several_programs_into_one_open_file_all_count(self):
        rules = self.mnt / "styx.rules"
        subprocess.run(["sh", "-c", '{ /bin/echo "kind=text match=^one: verb=default -> port:nobody"; '
                                    '/bin/echo "kind=text match=^two: verb=default -> port:nobody"; } > "$1"', "sh", str(rules)], check=True)
        for word in ("one:x", "two:x"):
            with self.assertRaises(OSError, msg=word):
                (self.mnt / "selection").write_text(word)

    # ---------------------------------------------------------------- 6.3 reads that wait
    def test_events_gives_the_journal_then_waits_and_events_log_ends(self):
        self.state(workspace=2)
        self.assertIn('"workspace"', (self.mnt / "events.log").read_text())
        w = self.waiter("events")
        first = w.read()
        self.assertTrue(first.wait())
        self.assertIn(b'"value":"2"', first.result)
        w.read()
        self.assertFalse(w.wait(0.5), "nothing new: the read waits")
        t0 = time.monotonic()
        self.assertEqual((self.mnt / "preset").read_text(), "STANDARD\n")   # the mount answers others meanwhile
        os.listdir(self.mnt / "win")
        self.assertLess(time.monotonic() - t0, 1.0)
        self.state(workspace=3)
        self.assertTrue(w.wait())
        e = json.loads(w.result)
        self.assertEqual((e["topic"], e["value"]), ("workspace", "3"))
        self.assertEqual(os.stat(self.mnt / "events").st_size, 0)

    def test_nonblocking_reads_say_eagain(self):
        w = self.waiter("styx/port/edit", flags=os.O_RDONLY | os.O_NONBLOCK).read()
        self.assertTrue(w.wait())
        self.assertEqual(getattr(w.error, "errno", None), errno.EAGAIN)

    def test_a_windows_event_file_says_what_changed_and_ends_when_it_closes(self):
        self.assertIn("event", os.listdir(self.mnt / "win/2"))
        w = self.waiter("win/2/event")
        w.read()
        self.assertFalse(w.wait(0.3))
        wins = lambda **two: [{"id": "1", "app": "foot", "title": "fish", "ws": 1, "geom": "0 0 800 600", "focused": False},
                              {"id": "2", "app": "firefox", "title": "Plan", "ws": 1, "geom": "0 0 900 700", "focused": True, **two}]
        self.state(windows=wins(title="Plan 9", ws=3))
        self.assertTrue(w.wait())
        lines = w.result.decode()
        while lines.count("\n") < 3:
            self.assertTrue(w.read().wait())
            lines += w.result.decode()
        self.assertEqual(lines.splitlines(), ["focus", "title Plan 9", "ws 3"])
        self.state(windows=[wins()[0]])
        got = b""
        while True:
            self.assertTrue(w.read().wait())
            if not w.result:
                break
            got += w.result
        self.assertEqual(got, b"gone\n")

    def test_ctrl_c_ends_a_waiting_cat(self):
        cat = subprocess.Popen(["cat", str(self.mnt / "styx/port/edit")], stdout=subprocess.PIPE)
        time.sleep(0.3)
        self.assertIsNone(cat.poll())
        t0 = time.monotonic()
        cat.send_signal(signal.SIGINT)
        cat.wait(timeout=3)
        self.assertLess(time.monotonic() - t0, 2.0)
        self.assertIn("edit\t0\t", (self.mnt / "styx/index").read_text())   # its reader is gone with it

    def test_many_waiting_readers_do_not_stall_the_mount(self):
        cats = [subprocess.Popen(["cat", str(self.mnt / "events")], stdout=subprocess.DEVNULL) for _ in range(20)]
        try:
            time.sleep(0.5)
            t0 = time.monotonic()
            for _ in range(20):
                (self.mnt / "workspace").read_text()
            self.assertLess(time.monotonic() - t0, 2.0)
        finally:
            for c in cats:
                c.send_signal(signal.SIGINT)
            for c in cats:
                c.wait(timeout=5)

    def test_a_shell_that_does_not_read_stalls_neither_the_disk_nor_the_end(self):
        """The events went into the pipe from the disk's own threads: 64 KB unread, and all of it stopped (2026-12-23)."""
        said = []

        def write_and_look():
            for n in range(300):
                (self.mnt / "clip/now").write_text(f"{n} " + "y" * 1000)
            said.append((self.mnt / "clip/now").read_text()[:4])
        threading.Thread(target=write_and_look, daemon=True).start()
        until = time.time() + 10
        while not said and time.time() < until:
            time.sleep(0.05)
        self.assertEqual(said, ["299 "])
        got = [read_event(self.proc, timeout=5.0) for _ in range(300)]     # and nothing was lost or changed places
        self.assertEqual([int(e["text"].split()[0]) for e in got], list(range(300)))
        for n in range(200):
            (self.mnt / "clip/now").write_text(f"{n} " + "z" * 1000)
        self.proc.send_signal(signal.SIGTERM)
        self.assertEqual(self.proc.wait(timeout=5), 0)

    def test_quit_and_sigterm_wake_waiting_readers_with_eof(self):
        for how in ("quit", "term"):
            with self.subTest(how=how):
                if how == "term":
                    self.tearDown()
                    self.setUp()
                self.state(workspace=5)
                ev = self.waiter("events").read()
                self.assertTrue(ev.wait())
                ev.read()
                port = self.waiter("styx/port/web").read()
                self.assertFalse(port.wait(0.3))
                t0 = time.monotonic()
                if how == "quit":
                    self.proc.stdin.write('{"cmd":"quit"}\n')
                    self.proc.stdin.flush()
                else:
                    self.proc.send_signal(signal.SIGTERM)
                self.assertTrue(ev.wait(5) and port.wait(5))
                self.assertEqual((ev.result, port.result), (b"", b""))
                for w in (ev, port):
                    w.close()
                self.proc.wait(timeout=5)
                self.assertLess(time.monotonic() - t0, 5.0)

    def test_ninep_serves_events_as_its_journal_and_refuses_files_that_wait(self):
        self.state(workspace=4)
        env = {**os.environ, "ZORIA_FS": str(self.mnt)}
        r = subprocess.run([str(BIN), "9p", "cat", "events"], capture_output=True, text=True, env=env, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('"value":"4"', r.stdout)
        r = subprocess.run([str(BIN), "9p", "cat", "win/1/event"], capture_output=True, text=True, env=env, timeout=10)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("local mount only", r.stderr)


class StyxRulesUnitTests(unittest.TestCase):
    """zoriafs plumb --dry-run: the port each rule offers, rules files without port= included."""

    def plumb(self, *args):
        r = subprocess.run([str(BIN), "plumb", "--dry-run", *args], capture_output=True, text=True, check=True)
        return [json.loads(l) for l in r.stdout.splitlines() if l.strip()]

    def test_default_rules_offer_edit_web_and_image(self):
        self.assertEqual(self.plumb("/tmp/a.c:3")[0]["port"], "edit")
        self.assertEqual(self.plumb("--verb", "edit", "/tmp/a.c")[0]["port"], "edit")
        self.assertEqual(self.plumb("https://example.org")[0]["port"], "web")
        r = self.plumb("/tmp/cat.png")[0]
        self.assertEqual((r["action"], r["port"]), ("quicklook:open", "image"))
        self.assertEqual(self.plumb("/tmp/a.md")[0]["port"], "")

    def test_an_old_rules_file_still_offers_ports_by_its_actions(self):
        with tempfile.TemporaryDirectory() as td:
            rules = Path(td) / "r"
            rules.write_text("kind=file match=.* verb=default -> weles:open\n"
                             "kind=url match=.* verb=default -> open:url\n")
            self.assertEqual(self.plumb("--rules", str(rules), "/tmp/a.png")[0]["port"], "edit")
            self.assertEqual(self.plumb("--rules", str(rules), "https://x.org")[0]["port"], "web")


if __name__ == "__main__":
    unittest.main()
