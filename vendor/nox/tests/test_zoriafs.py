"""ZORIA's desktop as files, as the engine lets a model see it (zoriafs.cpp): the approval loop without a model or FUSE."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


class ZoriaFs(unittest.TestCase):
    def test_it(self):
        with tempfile.TemporaryDirectory() as d:
            flags = subprocess.run(["pkg-config", "--cflags", "--libs", "Qt6Core", "Qt6Network"], capture_output=True, text=True, check=True).stdout.split()
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-fPIC", str(HERE / "zoriafs.cpp"), *flags, "-o", f"{d}/t"], check=True)
            r = subprocess.run([f"{d}/t"], env={**os.environ, "HOME": d}, capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stderr)


if __name__ == "__main__":
    unittest.main()
