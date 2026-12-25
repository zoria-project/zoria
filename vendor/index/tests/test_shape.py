"""The preset's shape (src/shape.hpp): which presets are bevelled or made of slabs, folders in the accent that can be told from
their ground, and nothing of it without ZORIA."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MAIN = r"""#include "shape.hpp"
#include <QGuiApplication>
#include <cstdio>
int main(int c, char** v) {
    QGuiApplication app(c, v);
    apptheme::Theme t;
    auto px = [](int n) { return n; };
    auto say = [&](const char* what) { printf("%s %d %d\n", what, int(shape::of(t)), int(shape::sheet(t, "#ccc8b8", px).size() > 0)); };
    t.surfaceStyle = "bevel"; say("alone");
    t.preset = "TEST"; say("bevel");
    printf("left %d\n", int(shape::sheet(t, "#ccc8b8", px).contains('@')));
    t.surfaceStyle = "slab"; say("slab");
    t.surfaceStyle = "glass"; say("glass");
    t.bg = "#ffffff"; t.dark = false; t.accent = "#cde8ff"; t.onAccent = "#102030";
    printf("tone %d\n", int(shape::contrast(shape::folderTone(t), QColor(t.bg)) >= 1.9));
    for (const char* n : {"folder", "folder-music", "user-home", "folder-red", "text-x-generic"}) printf("%s %d\n", n, int(shape::isFolder(n)));
    // a blue drawing with a hole comes out in the accent, its hole kept, and in the row's own ink where the row is filled
    QPixmap blue(16, 16); blue.fill(Qt::transparent);
    { QPainter g(&blue); g.fillRect(4, 4, 12, 12, QColor("#4a90e2")); }
    t.surfaceStyle = "bevel"; t.accent = "#2e7276"; t.onAccent = "#ffffff"; t.bg = "#c8c4b7";
    const QIcon icon = shape::worn(QIcon(blue), "folder", t);
    const QImage plain = icon.pixmap(16, 16).toImage(), picked = icon.pixmap(QSize(16, 16), QIcon::Selected).toImage();
    printf("hue %d hole %d picked %d\n", int(std::abs(plain.pixelColor(8, 8).hslHue() - QColor("#2e7276").hslHue()) <= 2), plain.pixelColor(1, 1).alpha(), int(picked.pixelColor(8, 8).lightness() > 240));
}
"""


class Shape(unittest.TestCase):
    def test_the_shape_follows_the_preset(self):
        with tempfile.TemporaryDirectory(prefix="shape-") as tmp:
            home = Path(tmp)
            (home / "t.cpp").write_text(MAIN)
            flags = subprocess.run(["pkg-config", "--cflags", "--libs", "Qt6Gui"], capture_output=True, text=True, check=True).stdout.split()
            subprocess.run(["g++", "-std=c++17", "-fPIC", f"-I{ROOT / 'src'}", str(home / "t.cpp"), "-o", str(home / "t"), *flags], check=True)
            r = subprocess.run([str(home / "t")], env={"PATH": "/usr/bin:/bin", "HOME": tmp, "QT_QPA_PLATFORM": "offscreen", "LANG": "C.UTF-8"}, capture_output=True, text=True, timeout=30)
            self.assertEqual(r.stdout.splitlines(), ["alone 0 0", "bevel 1 1", "left 0", "slab 2 1", "glass 0 0", "tone 1", "folder 1", "folder-music 1", "user-home 1",
                                                     "folder-red 0", "text-x-generic 0", "hue 1 hole 0 picked 1"], r.stderr)


if __name__ == "__main__":
    unittest.main()
