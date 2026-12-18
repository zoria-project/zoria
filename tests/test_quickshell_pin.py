"""Quickshell pinned (ROADMAP 10): scripts/build-quickshell.sh builds the pinned commit against the system's Qt into a
prefix of ZORIA's own, fetches only when told (--fetch), and rebuilds after a Qt update from the source it has.

No network: the "upstream" is a git repository made here, a CMake project whose install puts a qs script in bin/."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/build-quickshell.sh"
CMAKE = """cmake_minimum_required(VERSION 3.16)
project(fakeqs NONE)
set(DISTRIBUTOR "" CACHE STRING "who built it")
file(WRITE ${CMAKE_BINARY_DIR}/qs "#!/bin/sh\\necho 'Quickshell (distributed by ${DISTRIBUTOR})'\\n")
install(PROGRAMS ${CMAKE_BINARY_DIR}/qs DESTINATION bin)
"""


@unittest.skipUnless(all(shutil.which(c) for c in ("git", "cmake", "ninja")), "needs git, cmake and ninja")
class Pin(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.t = Path(tmp.name)
        up = self.t / "upstream"
        up.mkdir()
        (up / "CMakeLists.txt").write_text(CMAKE)
        git = ["git", "-C", str(up), "-c", "user.name=t", "-c", "user.email=t@t"]
        subprocess.run(["git", "init", "-q", str(up)], check=True)
        subprocess.run(git + ["add", "."], check=True)
        subprocess.run(git + ["commit", "-qm", "one"], check=True)
        self.commit = subprocess.run(["git", "-C", str(up), "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
        (up / "CMakeLists.txt").write_text(CMAKE + "# a later commit, not the pinned one\n")
        subprocess.run(git + ["commit", "-qam", "two"], check=True)
        subprocess.run(["git", "-C", str(up), "config", "uploadpack.allowReachableSHA1InWant", "true"], check=True)
        self.up = up
        self.pin = self.t / "quickshell.pin"
        self.pin.write_text(f"repo=file://{up}\ncommit={self.commit}\nversion=9.9\nmakedepends=cmake ninja\n")
        self.prefix = self.t / "data/zoria/quickshell"
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(("ZORIA_", "REVISH_", "ZAIAC_"))}
        self.env.update(ZORIA_QS_PIN=str(self.pin), ZORIA_QS_SRC=str(self.t / "src"), ZORIA_QS_PREFIX=str(self.prefix), ZORIA_QT_VERSION="6.1.0",
                        GIT_CONFIG_NOSYSTEM="1", HOME=str(self.t))

    def run_(self, *args):
        return subprocess.run(["sh", str(SCRIPT), *args], env=self.env, capture_output=True, text=True, timeout=300)

    def test_fetched_only_when_told_built_at_the_pin_and_rebuilt_after_qt(self):
        r = self.run_("--check")
        self.assertEqual(r.returncode, 1)
        self.assertIn("built    not yet", r.stdout)
        self.assertIn("not fetched", r.stdout)
        r = self.run_()
        self.assertEqual(r.returncode, 1)
        self.assertIn("--fetch downloads it", r.stderr)
        self.assertFalse((self.t / "src").exists())                                 # nothing fetched unasked
        r = self.run_("--fetch")
        self.assertEqual(r.returncode, 0, r.stderr[-1500:])
        qs = self.prefix / "bin/qs"
        self.assertIn("ZORIA (pinned, 9.9)", subprocess.run([str(qs)], capture_output=True, text=True).stdout)
        head = subprocess.run(["git", "-C", str(self.t / "src"), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual(head, self.commit)                                         # the pin, not the later commit
        self.assertEqual((self.prefix / "zoria-pin").read_text(), f"commit={self.commit}\nqt=6.1.0\nversion=9.9\n")
        r = self.run_("--check")
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertIn("state    fresh", r.stdout)
        before = qs.stat().st_mtime_ns
        self.assertEqual(self.run_("--if-stale").returncode, 0)
        self.assertEqual(qs.stat().st_mtime_ns, before)                             # fresh: left alone
        # a Qt update: stale, rebuilt from the source here, with no upstream to ask
        self.up.rename(self.t / "upstream-gone")
        self.env["ZORIA_QT_VERSION"] = "6.2.0"
        r = self.run_("--check")
        self.assertEqual(r.returncode, 1)
        self.assertIn("stale: Qt changed", r.stdout)
        r = self.run_("--if-stale")
        self.assertEqual(r.returncode, 0, r.stderr[-1500:])
        self.assertIn("qt=6.2.0", (self.prefix / "zoria-pin").read_text())
        self.assertEqual(sorted(p.name for p in self.prefix.parent.iterdir()), ["quickshell"])   # no half build left beside it

    def test_a_pin_that_is_not_a_full_commit_or_a_changed_source_is_refused(self):
        self.pin.write_text(f"repo=file://{self.up}\ncommit={self.commit[:12]}\n")
        r = self.run_("--fetch")
        self.assertEqual(r.returncode, 2)
        self.assertIn("not a full commit", r.stderr)
        self.pin.write_text(f"repo=file://{self.up}\ncommit={self.commit}\nversion=9.9\n")
        self.assertEqual(self.run_("--fetch").returncode, 0)
        (self.t / "src/CMakeLists.txt").write_text("# changed here\n")
        self.env["ZORIA_QT_VERSION"] = "6.3.0"
        r = self.run_("--if-stale")
        self.assertEqual(r.returncode, 1)
        self.assertIn("changes of its own", r.stderr)


if __name__ == "__main__":
    unittest.main()
