#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Weles's windows as files (ROADMAP 174): bin/revish-weles serves them like acme; bin/weles-plain serves nothing."""
import errno
import os
import signal
import subprocess
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ZORIA, PLAIN = ROOT / "bin/revish-weles", ROOT / "bin/weles-plain"


def session(home):
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QPA_PLATFORMTHEME="basic", HOME=str(home),
               XDG_RUNTIME_DIR=str(home / "run"), XDG_CONFIG_HOME=str(home / "cfg"), XDG_STATE_HOME=str(home / "state"),
               XDG_DATA_HOME=str(home / "data"), XDG_CACHE_HOME=str(home / "cache"), ZORIA_FS=str(home / "nodesk"))
    for k in ("WELES_FS", "WELES_NO_FS", "winid", "DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(k, None)
    (home / "run").mkdir(mode=0o700, exist_ok=True)
    return env


def wait(cond, what, timeout=10):
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            return
        time.sleep(0.05)
    raise AssertionError(what)


@unittest.skipUnless(ZORIA.exists() and os.path.exists("/dev/fuse"), "needs bin/revish-weles and /dev/fuse")
class WindowsAsFiles(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.home = Path(self.tmp.name)
        self.file = self.home / "a.txt"
        self.file.write_text("alpha\nbeta gamma\nlast line\n")
        self.proc = subprocess.Popen([str(ZORIA), str(self.file)], env=session(self.home),
                                     stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        self.m = self.home / "run/weles" / str(self.proc.pid)
        wait(lambda: (self.m / "1/body").exists(), "the mount and window 1")

    def tearDown(self):
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait()
        self.proc.stderr.close()
        wait(lambda: str(self.home) not in Path("/proc/mounts").read_text(), "auto_unmount after the editor ends")
        self.tmp.cleanup()

    def w(self, rel, text, mode="w"):
        with open(self.m / rel, mode) as f:
            f.write(text)

    def r(self, rel):
        return (self.m / rel).read_text()

    def test_layout_body_tag_ctl_index(self):
        self.assertEqual(sorted(os.listdir(self.m)), ["1", "ctl", "focus", "index", "log", "new"])
        self.assertEqual(sorted(os.listdir(self.m / "1")), ["addr", "body", "ctl", "data", "event", "tag", "xdata"])
        self.assertEqual(self.r("1/body"), "alpha\nbeta gamma\nlast line\n")
        self.assertTrue(self.r("1/tag").startswith(f"{self.file} Del Snarf Undo Redo | Look"))
        fields = self.r("1/ctl").split()
        self.assertEqual(fields[:5], ["1", str(len(self.r("1/tag"))), "27", "0", "0"])   # acme's first five
        self.assertEqual(self.r("index").split()[0], "1")
        self.assertEqual(self.r("focus"), "1\n")
        self.assertEqual((self.home / "run/weles/current").readlink(), Path(str(self.proc.pid)))

    def test_addresses_and_data(self):
        self.w("1/addr", "/beta/")
        self.assertEqual(self.r("1/addr").split(), ["6", "10"])
        self.assertEqual(self.r("1/xdata"), "beta")
        self.assertEqual(self.r("1/data"), "beta gamma\nlast line\n")      # from addr to the end
        self.w("1/data", "BETA")
        self.assertEqual(self.r("1/body"), "alpha\nBETA gamma\nlast line\n")
        self.assertEqual(self.r("1/addr").split(), ["10", "10"])           # after what was written
        self.w("1/addr", "2")
        self.assertEqual(self.r("1/xdata"), "BETA gamma\n")
        self.w("1/addr", "1,2")
        self.assertEqual(self.r("1/xdata"), "alpha\nBETA gamma\n")
        self.w("1/addr", "#0,#5")
        self.assertEqual(self.r("1/xdata"), "alpha")
        self.w("1/addr", "/gamma/,$")
        self.assertEqual(self.r("1/xdata"), "gamma\nlast line\n")
        self.w("1/addr", "/ gamma/")
        open(self.m / "1/data", "w").close()                               # `: > data` empties addr
        self.assertEqual(self.r("1/body"), "alpha\nBETA\nlast line\n")
        self.w("1/addr", "$")
        self.w("1/addr", "?alpha?")                                        # backward, wrapping
        self.assertEqual(self.r("1/addr").split(), ["0", "5"])
        for bad in ("/nomatch/", "9", "#999", "3,1", "x"):
            with self.assertRaises(OSError) as e:
                self.w("1/addr", bad + "\n")
            self.assertEqual(e.exception.errno, errno.EINVAL, bad)
        self.assertEqual(self.r("1/addr").split(), ["0", "5"], "a refused address leaves addr")

    def test_body_replace_append_put_get(self):
        self.w("1/body", "new text\n")
        self.w("1/body", "more\n", "a")
        self.assertEqual(self.r("1/body"), "new text\nmore\n")
        self.assertEqual(self.r("1/ctl").split()[4], "1", "dirty")
        self.w("1/ctl", "put\n")
        self.assertEqual(self.file.read_text(), "new text\nmore\n")
        self.assertEqual(self.r("1/ctl").split()[4], "0")
        self.file.write_text("from disk\n")
        self.w("1/ctl", "get\n")
        self.assertEqual(self.r("1/body"), "from disk\n")
        with self.assertRaises(OSError) as e:
            self.w("1/ctl", "explode\n")
        self.assertEqual(e.exception.errno, errno.EINVAL)
        with self.assertRaises(OSError):
            self.w("1/tag", "x")

    def test_new_name_put_del_and_focus(self):
        n = self.r("new").strip()
        self.assertEqual(n, "2")
        self.assertEqual(self.r("focus"), "2\n")
        self.w(f"{n}/body", "made by a script\n")
        with self.assertRaises(OSError) as e:
            self.w(f"{n}/ctl", "put\n")                                    # no name yet
        self.assertEqual(e.exception.errno, errno.EINVAL)
        target = self.home / "b.txt"
        self.w(f"{n}/ctl", f"name {target}\nput\n")
        self.assertEqual(target.read_text(), "made by a script\n")
        self.w("focus", "1\n")
        self.assertEqual(self.r("focus"), "1\n")
        self.w(f"{n}/body", "unsaved", "a")
        with self.assertRaises(OSError) as e:
            self.w(f"{n}/ctl", "del\n")
        self.assertEqual(e.exception.errno, errno.EBUSY)
        self.w(f"{n}/ctl", "delete\n")
        wait(lambda: not (self.m / n).exists(), "window 2 gone")
        self.w("ctl", f"open {target}:1\n")
        self.assertIn(str(target), self.r("index"))
        with self.assertRaises(OSError):
            self.w("ctl", "open relative.txt\n")

    def test_events_log_and_waiting_readers(self):
        got, log = [], []
        ev = os.open(self.m / "1/event", os.O_RDWR)
        with self.assertRaises(OSError) as e:
            os.open(self.m / "1/event", os.O_RDONLY)                       # one program at a time, as in acme
        self.assertEqual(e.exception.errno, errno.EBUSY)
        lg = os.open(self.m / "log", os.O_RDONLY)

        def drain(fd, out):
            try:
                while chunk := os.read(fd, 4096):
                    out.append(chunk.decode())
            except OSError:
                pass

        threads = [threading.Thread(target=drain, args=(ev, got), daemon=True),
                   threading.Thread(target=drain, args=(lg, log), daemon=True)]
        for t in threads:
            t.start()
        self.w("1/addr", "#0")
        self.w("1/data", "X")
        self.w("1/addr", "/gamma/")
        open(self.m / "1/data", "w").close()
        n = self.r("new").strip()
        self.w(f"{n}/ctl", "del\n")
        wait(lambda: "".join(got).count("\n") >= 2 and "del" in "".join(log), "events and log lines")
        self.assertEqual("".join(got), "EI0 1 0 1 X\nED12 17 0 0 \n")
        lines = "".join(log).splitlines()
        self.assertEqual([l.split()[:2] for l in lines[:3]], [[n, "new"], [n, "focus"], [n, "del"]])
        os.close(ev)
        os.close(lg)

    def test_a_signal_ends_a_waiting_read(self):
        reader = subprocess.Popen(["cat", str(self.m / "1/event")], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.4)
        self.assertIsNone(reader.poll(), "the read waits for an event")
        reader.send_signal(signal.SIGTERM)
        reader.wait(timeout=3)
        self.assertEqual(open(self.m / "1/event").close(), None, "the event file is free again")

    def test_a_killed_editor_leaves_no_mount_and_the_next_cleans_its_folder(self):
        old = self.m
        self.proc.kill()
        self.proc.wait()
        wait(lambda: str(old) not in Path("/proc/mounts").read_text(), "auto_unmount")
        self.proc = subprocess.Popen([str(ZORIA)], env=session(self.home), stdout=subprocess.DEVNULL,
                                     stderr=subprocess.PIPE)
        self.m = self.home / "run/weles" / str(self.proc.pid)
        wait(lambda: (self.m / "index").exists(), "second instance")
        wait(lambda: not old.exists(), "the dead instance's folder is removed")


@unittest.skipUnless(PLAIN.exists(), "needs bin/weles-plain")
class PlainEditor(unittest.TestCase):
    def test_the_plain_build_serves_nothing_and_knows_no_zoria(self):
        with tempfile.TemporaryDirectory() as t:
            home = Path(t)
            proc = subprocess.Popen([str(PLAIN)], env=session(home), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                time.sleep(2)
                self.assertIsNone(proc.poll(), "weles-plain starts")
                self.assertFalse((home / "run/weles").exists())
            finally:
                proc.kill()
                proc.wait()
        data = PLAIN.read_bytes()
        for word in (b"STYX", b"plumb.rules", b"Reveal in INDEX", b"Show ZORIA Panel", b"fuse_mount"):
            self.assertNotIn(word, data, word)
        self.assertIn(b"Open Selection", data)


if __name__ == "__main__":
    unittest.main()
