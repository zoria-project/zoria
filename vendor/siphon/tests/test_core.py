"""SIPHON's rules and queue, with stand-ins for yt-dlp, aria2 and curl: nothing here touches the network or your files."""
import json
import os
import shlex
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = tempfile.TemporaryDirectory(prefix="siphon-test-")
TOOL = """#!/bin/sh
printf '%s\\n' "$(basename "$0") $*" >> "$LOG"
for u; do :; done
case $u in
*slow*) sleep 300 & echo $! > "$LOG.child"; echo "PROG 40%|1MiB/s|00:09|9MiB"; wait ;;
*stubborn*) trap '' TERM; echo $$ > "$LOG.child"; while :; do sleep 0.2; done ;;
*bad*) echo "ERROR: gone" >&2; exit 3 ;;
*) echo "TITLE A film"; echo "PROG 100%|||"; sleep 0.2; echo "FILE $PWD/film.mp4" ;;
esac
"""


def setUpModule():
    flags = {k: shlex.split(subprocess.run(["pkg-config", k, "Qt6Core"], capture_output=True, text=True, check=True).stdout) for k in ("--cflags", "--libs")}
    jobs = [subprocess.Popen(["g++", "-std=c++20", "-O1", "-g1", "-fPIC", "-Wall", "-Wextra", *shlex.split(os.environ.get("CXXFLAGS", "")), *flags["--cflags"], f"-I{ROOT}/src",
                              str(ROOT / f"tests/{n}.cpp"), "-o", f"{BUILD.name}/{n}", *flags["--libs"]]) for n in ("rules", "queue")]
    assert all([j.wait() == 0 for j in jobs])


def alive(pid):
    try:
        return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[0] != "Z"
    except OSError:
        return False


class Rules(unittest.TestCase):
    def test_what_is_understood(self):
        table = {
            "part 90|": "01:30 – end|To end|*90-inf| [01-30 – end]",
            "part 1:30-2:45|": "01:30 – 02:45|01:15|*90-165| [01-30 – 02-45]",
            "part 1m30s|1h2m3s": "01:30 – 1:02:03|1:00:33|*90-3723| [01-30 – 1-02-03]",
            "part 10.5|12": "00:10.5 – 00:12|00:01.5|*10.5-12| [00-10.5 – 00-12]",
            "part 1:75|": "! Use seconds, mm:ss, hh:mm:ss or 1m30s",
            "part 999999999999999999999|": "! Use seconds, mm:ss, hh:mm:ss or 1m30s",
            "part 5|2": "! End must be after start",
            "part |": "! Enter a start or end time",
            "link https://x/watch?v=a&t=1m30s": "01:30|",
            "link https://x/a#t=10,20": "00:10|00:20",
            "link https://x/?start=5&end=3": "00:05|",
            "link https://x/": "|",
            "progress PROG  45.3%|4.1MiB/s|00:12|  10MiB": "0.453|4.1MiB/s|00:12|10MiB",
            "progress PROG NA|Unknown|NA|N/A": "-1|||",
            "progress [#2089b0 400KiB/33MiB(1%) CN:1 DL:115KiB ETA:4m51s]": "0.01|115KiB/s|4m51s|33MiB",
            "progress ######  45.2%": "0.452|||",
            "progress PROG 100%|||": "0.99|||",
            "progress hello": "-",
            "tool auto|yt-dlp,curl|https://a/b.iso?x=1": "curl",
            "tool audio|curl|https://a": "",
            "tool auto|curl|magnet:?x": "",
            "tool auto|yt-dlp,aria2c|https://a/v": "yt-dlp",
            "why [ERROR] CUID#7 - Download aborted.~Exception: [AbstractCommand.cc:856] errorCode=1 Failed to establish connection~If there are any errors, then see the log file.": "Failed to establish connection",
            "why curl: (7) Could not connect": "Could not connect", "why WARNING: a~ERROR: [site] gone~more": "[site] gone", "why one~two": "two",
            "good --exec=x": "0", "good https://a b": "0", "good file:///etc/passwd": "0", "good https://a": "1"}
        out = subprocess.run([f"{BUILD.name}/rules"], input="\n".join(table) + "\n", capture_output=True, text=True, check=True).stdout.splitlines()
        self.assertEqual(dict(zip(table, out)), table)


class RealTools(unittest.TestCase):
    """aria2 and curl themselves, against a server on this machine."""
    def test_a_file_and_one_that_is_not_there(self):
        import http.server
        import threading

        class Files(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                there = "film" in self.path
                self.send_response(200 if there else 404)
                self.send_header("Content-Length", "5" if there else "0")
                self.end_headers()
                self.wfile.write(b"hello" if there else b"")

            def log_message(self, *a):
                pass

        httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Files)
        threading.Thread(target=httpd.serve_forever, daemon=True).start()
        self.addCleanup(lambda: (httpd.shutdown(), httpd.server_close()))
        base = f"http://127.0.0.1:{httpd.server_address[1]}"
        for tool in ("aria2c", "curl"):
            if not shutil.which(tool):
                continue
            with self.subTest(tool), tempfile.TemporaryDirectory(dir=BUILD.name) as d:
                os.mkdir(f"{d}/bin")
                os.symlink(shutil.which(tool), f"{d}/bin/{tool}")
                p = subprocess.Popen([f"{BUILD.name}/queue"], env={"PATH": f"{d}/bin", "HOME": d, "LANG": "C.UTF-8"}, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
                p.stdin.write("".join(json.dumps(o) + "\n" for o in ({"do": "add", "url": base + "/film.iso"}, {"do": "add", "url": base + "/none.iso"})))
                seen = [p.stdout.readline() for _ in range(4)]
                p.stdin.write('{"do": "state"}\n')
                a, b = json.loads(p.stdout.readline())["jobs"]
                p.stdin.close()
                p.wait(10)
                p.stdout.close()
                self.assertEqual((a["title"], a["status"], a["file"]), ("film.iso", "done", f"{d}/Downloads/film.iso"), seen)
                self.assertEqual(Path(a["file"]).read_text(), "hello")
                self.assertEqual(b["status"], "failed")
                self.assertRegex(b["said"], "(?i)not found|404")


class Queue(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="siphon-q-", dir=BUILD.name))
        (self.tmp / "bin").mkdir()
        for t in ("yt-dlp", "aria2c", "curl", "ffmpeg"):
            (self.tmp / "bin" / t).write_text(TOOL)
            (self.tmp / "bin" / t).chmod(0o755)
        self.log = self.tmp / "log"
        env = {"PATH": f"{self.tmp}/bin:/usr/bin:/bin", "HOME": str(self.tmp), "LOG": str(self.log), "LANG": "C.UTF-8", "XDG_CONFIG_HOME": f"{self.tmp}/config"}
        self.p = subprocess.Popen([f"{BUILD.name}/queue"], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        self.addCleanup(self.stop)
        self.do("set", dir="~/got here", parallel=2)

    def stop(self):
        if self.p.poll() is None:
            self.p.stdin.close()
            self.p.wait(10)
        self.p.stdout.close()

    def do(self, what, **o):
        self.p.stdin.write(json.dumps({"do": what, **o}) + "\n")

    def line(self):
        while (s := self.p.stdout.readline()).startswith("ended"):
            pass
        return s.strip()

    def add(self, url, **o):
        self.do("add", url=url, **o)
        return int(self.line())

    def state(self):
        self.do("state")
        return json.loads(self.line())

    def until(self, id, *status):
        for _ in range(100):
            j = next(j for j in self.state()["jobs"] if j["id"] == id)
            if j["status"] in status:
                return j
            time.sleep(0.05)
        self.fail(j)

    def child(self):
        f = Path(f"{self.log}.child")
        for _ in range(100):
            if f.exists() and f.read_text().strip():
                return int(f.read_text())
            time.sleep(0.05)
        self.fail("no downloader")

    def test_a_film_a_part_and_what_is_refused(self):
        j = self.until(self.add("https://site/film", mode="audio", **{"from": "1:30", "to": "2:00"}), "done")
        self.assertEqual((j["title"], j["pct"], j["file"], j["part"]), ("A film", 1, f"{self.tmp}/got here/film.mp4", "01:30 – 02:00"))
        said = self.log.read_text()
        self.assertIn("--download-sections *90-120", said)
        self.assertIn("--audio-format mp3", said)
        for bad in ("--exec=rm", "file:///etc/passwd", "https://a b", ""):
            self.assertEqual(self.add(bad), 0)
        self.assertEqual(self.add("https://site/film", **{"from": "5", "to": "2"}), 0)
        self.assertEqual(self.add("https://site/film", mode="file", **{"from": "5"}), 0)

    def test_two_at_a_time_and_a_stop_takes_what_it_started(self):
        ids = [self.add(f"https://site/slow{i}") for i in range(3)]
        s = self.state()
        self.assertEqual((s["running"], s["queued"]), (2, 1))
        self.child()
        time.sleep(0.3)
        pid = self.child()
        self.assertTrue(alive(pid))
        for i in ids[:2]:
            self.do("cancel", id=i)
        self.assertEqual(self.until(ids[0], "cancelled")["pct"], -1)
        self.until(ids[1], "cancelled")
        self.until(ids[2], "running")
        self.assertFalse(alive(pid))
        self.do("forget", id=ids[2])                                  # running: stays
        self.do("clear")
        self.assertEqual([j["id"] for j in self.state()["jobs"]], ids[2:])

    def test_one_that_does_not_listen_is_killed(self):
        i = self.add("https://site/stubborn")
        pid = self.child()
        self.do("cancel", id=i)
        self.until(i, "cancelled")
        self.assertFalse(alive(pid))

    def test_a_failure_says_why_and_can_be_tried_again(self):
        i = self.add("https://site/bad.zip")
        j = self.until(i, "failed")
        self.assertEqual((j["tool"], j["said"]), ("aria2c", "gone"))
        self.do("retry", id=i)
        self.until(i, "failed")
        self.assertEqual(self.log.read_text().count("aria2c"), 2)

    def test_none_outlives_it(self):
        self.add("https://site/slow")
        pid = self.child()
        self.stop()
        time.sleep(0.2)
        self.assertFalse(alive(pid))

    def test_another_programs_download_is_listed_and_not_stopped(self):
        r = dict(key="dragnet:1", title="page.pdf", url="https://a/page.pdf", size="2 MB")
        self.do("report", pct=0.5, status="running", **r)
        j = self.state()["jobs"][0]
        self.assertEqual((j["tool"], j["pct"], j["status"]), ("dragnet", 0.5, "running"))
        self.do("cancel", id=j["id"])
        self.assertEqual(self.state()["running"], 1)
        self.assertEqual(self.add("https://site/slow1"), 2)
        self.assertEqual(self.add("https://site/slow2"), 3)
        self.assertEqual(self.state()["running"], 3)                  # it takes no place of ours
        self.do("report", pct=1, status="done", file="/x/page.pdf", **r)
        self.assertEqual(self.until(1, "done")["file"], "/x/page.pdf")


if __name__ == "__main__":
    unittest.main()
