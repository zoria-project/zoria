"""tools/apps/appdialogs.hpp: the one size rule for the dialogs of the shell's own programs (ROADMAP 196). The dialogs
Qt makes by itself (what DRAGNET shows for a web page's alert, prompt or file chooser) are held to the common least
size when they show, scaled with the interface and never past the screen. A small program built here, offscreen."""
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

PROGRAM = r'''
#include "appdialogs.hpp"
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <cstdio>
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    appdialogs::install(&app, QByteArray(argv[1]).toInt());
    QJsonArray out;
    auto measure = [&out](QDialog* d, const char* name) {
        QTimer::singleShot(0, d, [d, name, &out] {
            QJsonObject o{{"dialog", name}, {"width", d->width()}, {"height", d->height()},
                          {"minimumWidth", d->minimumWidth()}, {"minimumHeight", d->minimumHeight()}};
            out.append(o);
            d->reject();
        });
        d->exec();
    };
    QInputDialog ask;
    ask.setLabelText("A name:");
    measure(&ask, "input");
    QFileDialog files(nullptr, "Upload", QDir::tempPath());
    files.setOption(QFileDialog::DontUseNativeDialog);
    measure(&files, "files");
    QMessageBox box(QMessageBox::Information, "A page says", "Hello");
    measure(&box, "message");
    QDialog fitted;
    fitted.setProperty("fitted", true);
    fitted.resize(200, 100);
    measure(&fitted, "fitted");
    QByteArray text = QJsonDocument(out).toJson(QJsonDocument::Compact);
    fwrite(text.constData(), 1, size_t(text.size()), stdout);
    return 0;
}
'''


class StockDialogs(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        d = Path(cls.dir.name)
        (d / "harness.cpp").write_text(PROGRAM)
        flags = subprocess.run(["pkg-config", "--cflags", "--libs", "Qt6Widgets"], capture_output=True, text=True, check=True).stdout.split()
        subprocess.run(["c++", "-std=c++17", "-fPIC", f"-I{ROOT / 'tools/apps'}", str(d / "harness.cpp"), *flags, "-o", str(d / "harness")], check=True)
        cls.program = d / "harness"

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def run_at(self, scale, w, h):
        config = Path(self.dir.name) / f"screen-{w}x{h}.json"
        config.write_text(json.dumps({"screens": [{"name": "s", "x": 0, "y": 0, "width": w, "height": h, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}]}))
        env = dict(os.environ, QT_QPA_PLATFORM=f"offscreen:configfile={config}", HOME=self.dir.name)
        r = subprocess.run([str(self.program), str(scale)], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        return {d["dialog"]: d for d in json.loads(r.stdout)}

    def test_stock_dialogs_open_at_least_at_the_common_size(self):
        got = self.run_at(100, 1920, 1080)
        for name in ("input", "files"):
            with self.subTest(dialog=name):
                self.assertGreaterEqual(got[name]["width"], 520)
                self.assertGreaterEqual(got[name]["height"], 190)
                self.assertGreaterEqual(got[name]["minimumWidth"], 520)    # what the window manager is told
        self.assertGreaterEqual(got["message"]["width"], 400)       # a message box: its text is given the room
        self.assertEqual((got["fitted"]["width"], got["fitted"]["height"]), (200, 100))   # sized by its program: left alone

    def test_they_grow_with_the_interface_and_stay_on_the_screen(self):
        got = self.run_at(150, 1920, 1080)
        self.assertGreaterEqual(got["input"]["width"], 780)
        got = self.run_at(200, 800, 600)
        for d in got.values():
            with self.subTest(dialog=d["dialog"]):
                if d["dialog"] != "message":
                    self.assertLessEqual(d["width"], 720)
                    self.assertLessEqual(d["height"], 540)


if __name__ == "__main__":
    unittest.main()
