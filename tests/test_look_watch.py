"""The programs' copy of the shell's look (tools/apps/apptheme.hpp): a preset switched while a program is still building its
window, after it read the look and before it watches the file, must reach it. INDEX stayed in the last preset's colours."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = r'''
#include <memory>
#include <QCoreApplication>
#include "apptheme.hpp"
#include <cstdio>
static void put(const char* name) {
    QFile f(apptheme::path() + ".tmp");
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QByteArray("{\"preset\": \"") + name + "\"}"); f.close();
    QFile::remove(apptheme::path()); QFile::rename(apptheme::path() + ".tmp", apptheme::path());
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    put("FIRST");
    apptheme::Theme t = apptheme::load();
    printf("start %s\n", qPrintable(t.preset));
    if (argc > 1) put("SECOND");                                    // the window is being built; nothing watches yet
    apptheme::watch(&app, [](const apptheme::Theme& n) { printf("now %s\n", qPrintable(n.preset)); });
    QTimer::singleShot(600, &app, [] { put("THIRD"); });
    QTimer::singleShot(1400, &app, &QCoreApplication::quit);
    return app.exec();
}
'''


@unittest.skipUnless(shutil.which("c++") and subprocess.run(["pkg-config", "--exists", "Qt6Core"]).returncode == 0, "needs a compiler and Qt")
class LookWatch(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        d = Path(cls.tmp.name)
        (d / "t.cpp").write_text(SOURCE)
        flags = subprocess.check_output(["pkg-config", "--cflags", "--libs", "Qt6Core"], text=True).split()
        subprocess.run(["c++", "-std=c++17", "-fPIC", "-I", str(ROOT / "tools/apps"), str(d / "t.cpp"), "-o", str(d / "t"), *flags], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_it(self, *args):
        with tempfile.TemporaryDirectory(dir=self.tmp.name) as state:
            (Path(state) / "zoria").mkdir()
            (Path(state) / "zoria/app-theme.json").write_text(json.dumps({"preset": "OLD"}))
            env = {k: v for k, v in os.environ.items() if not k.startswith(("ZORIA_", "REVISH_", "ZAIAC_"))}
            return subprocess.check_output([str(Path(self.tmp.name) / "t"), *args], env={**env, "XDG_STATE_HOME": state}, text=True, timeout=20).split("\n")[:-1]

    def test_a_change_between_reading_and_watching_arrives(self):
        self.assertEqual(self.run_it("late"), ["start FIRST", "now SECOND", "now THIRD"])

    def test_nothing_is_repainted_when_nothing_changed(self):
        self.assertEqual(self.run_it(), ["start FIRST", "now THIRD"])


if __name__ == "__main__":
    unittest.main()
