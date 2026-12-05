#!/usr/bin/env python3
"""Render the actual AppIcon at 100%, 150% and 200%; requires an OpenGL context.

No desktop configuration is loaded or modified. All runtime files live in a
temporary directory. This intentionally fails when shaders do not render.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from PySide6.QtGui import QImage


def main():
    repo = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(prefix="revish-icons-") as tmp:
        base = Path(tmp)
        (base / "config").mkdir()
        (base / "components").mkdir()
        (base / "runtime").mkdir(mode=0o700)
        for name in ("Theme.qml", "Config.qml"):
            shutil.copy(repo / "config" / name, base / "config" / name)
        shutil.copy(repo / "components/AppIcon.qml", base / "components/AppIcon.qml")
        (base / "fixture.svg").write_text('<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32"><path fill="#000" d="M4 4h24v24H4z"/></svg>')
        colors = ["#18232d", "#f1f7fc", "#1b1d21", "#132c40", "#f4f5f7"]
        backgrounds = ["#f4f6f8", "#263e55", "#f4f5f7", "#b8dcf5", "#1b1d21"]
        (base / "shell.qml").write_text('''import QtQuick
import Quickshell
import qs.components
import qs.config
ShellRoot {
    Component.onCompleted: { Config.iconStyle = "theme"; Config.iconThemeMonochrome = true }
    Window {
        id: win; visible: true; width: 400; height: 80
        Row {
            Repeater {
                model: COLORS
                Rectangle {
                    required property string modelData
                    required property int index
                    width: 80; height: 80; color: BACKGROUNDS[index]
                    AppIcon { anchors.centerIn: parent; width: 32; height: 32; source: SOURCE; ink: parent.modelData }
                }
            }
        }
        Timer { interval: 1200; running: true; onTriggered: win.contentItem.grabToImage(function(result) { result.saveToFile(OUTPUT); Qt.quit() }) }
    }
}
'''.replace("COLORS", json.dumps(colors)).replace("BACKGROUNDS", json.dumps(backgrounds))
            .replace("SOURCE", json.dumps((base / "fixture.svg").as_uri()))
            .replace("OUTPUT", json.dumps(str(base / "result.png"))))
        for scale in (1, 1.5, 2):
            env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="rhi",
                       QSG_RHI_BACKEND="opengl", QT_SCALE_FACTOR=str(scale),
                       XDG_RUNTIME_DIR=str(base / "runtime"), XDG_CACHE_HOME=str(base / "cache"),
                       XDG_STATE_HOME=str(base / "state"))
            result = base / "result.png"
            result.unlink(missing_ok=True)
            process = subprocess.run(["qs", "-p", str(base)], env=env, capture_output=True, text=True, timeout=15)
            if process.returncode or not result.exists():
                raise RuntimeError(process.stdout + process.stderr)
            image = QImage(str(result))
            factor = image.width() / 400
            for index, expected in enumerate(colors):
                actual = image.pixelColor(round((index * 80 + 40) * factor), round(40 * factor)).name()
                assert actual == expected, (scale, index, actual, expected)
                corner = image.pixelColor(round((index * 80 + 25) * factor), round(25 * factor)).name()
                assert corner == backgrounds[index], ("alpha mask", scale, index, corner)
            print(f"PASS {scale * 100:g}%: Aero content/chrome, Porcelain, selected Aero/Porcelain; alpha preserved")


if __name__ == "__main__":
    main()
