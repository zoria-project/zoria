"""A folder that names a small line drawing as its icon is drawn as its neighbours are (src/foldericon.hpp), in a theme made here."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MAIN = """#include "foldericon.hpp"
#include <QGuiApplication>
#include <cstdio>
int main(int c, char** v) {
    QGuiApplication app(c, v);
    QIcon::setThemeSearchPaths({v[1]}); QIcon::setThemeName("mine");
    for (int i = 2; i < c; i++) printf("%s\\n", qPrintable(foldericon::drawn(v[i])));
}
"""


class FolderIcon(unittest.TestCase):
    def test_a_line_drawing_is_not_a_folder(self):
        with tempfile.TemporaryDirectory(prefix="ficon-") as tmp:
            home = Path(tmp)
            for theme, names, more in (("mine", ("folder", "folder-music"), "Inherits=other\n"), ("other", ("folder-development", "folder-development-symbolic", "folder-games"), "")):
                (home / theme / "places/48").mkdir(parents=True)
                (home / theme / "index.theme").write_text(f"[Icon Theme]\nName={theme}\n{more}Directories=apps/48,places/48\n\n[places/48]\nSize=48\n")
                for n in names:
                    (home / theme / "places/48" / (n + ".svg")).write_text("<svg xmlns='http://www.w3.org/2000/svg' width='48' height='48'/>")
            # and one it has only as a small drawing, as ColorFlow has folder-development
            (home / "mine/places/16").mkdir()
            (home / "mine/places/16/folder-games.svg").write_text("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'/>")
            (home / "mine/index.theme").write_text("[Icon Theme]\nName=mine\nInherits=other\nDirectories=places/16,places/48\n\n[places/16]\nSize=16\nType=Fixed\n\n"
                                                   "[places/48]\nSize=48\nMinSize=22\nMaxSize=512\nType=Scalable\n")
            (home / "t.cpp").write_text(MAIN)
            flags = subprocess.run(["pkg-config", "--cflags", "--libs", "Qt6Gui"], capture_output=True, text=True, check=True).stdout.split()
            subprocess.run(["g++", "-std=c++17", "-fPIC", f"-I{ROOT / 'src'}", str(home / "t.cpp"), "-o", str(home / "t"), *flags], check=True)
            asked = ["folder-development-symbolic", "folder-music-symbolic", "folder-games-symbolic", "folder-games", "/a/b-symbolic", "folder-music", ""]
            r = subprocess.run([str(home / "t"), tmp, *asked], env={"PATH": "/usr/bin:/bin", "HOME": tmp, "QT_QPA_PLATFORM": "offscreen", "LANG": "C.UTF-8"}, capture_output=True, text=True, timeout=30)
            # not here: the plain folder; here: its full icon; one chosen by hand, a picture and a full name stay as they are
            self.assertEqual(r.stdout.split("\n")[:-1], ["", "folder-music", "", "folder-games", "/a/b-symbolic", "folder-music", ""], r.stderr)


if __name__ == "__main__":
    unittest.main()
