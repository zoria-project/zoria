"""Use an offscreen panel and a fake notify-send. Never query network state."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("qs"), "needs Quickshell")
class Mute(unittest.TestCase):
    def test_switch_cli_and_notification_action(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ("config", "services", "components", "modules"):
                shutil.copytree(ROOT / name, root / name)
            for name in ("presets", "scripts", "assets"):
                (root / name).symlink_to(ROOT / name)
            notify = root / "notify-send"
            notify.write_text('#!/bin/sh\necho "$@" >> "$HOME/notices"\necho mute\n')
            notify.chmod(0o755)
            (root / "shell.qml").write_text("""
import QtQuick
import Quickshell
import qs.services
import qs.config
import qs.modules.panels
ShellRoot {
    NetPanel { id: panel }
    function findSwitch(item) {
        if (item.objectName === "sonarNotices") return item
        for (const child of item.children) {
            const found = findSwitch(child)
            if (found) return found
        }
        return null
    }
    Timer {
        interval: 600
        running: true
        onTriggered: {
            const toggle = findSwitch(panel.contentItem)
            if (!toggle || toggle.checked) return              // off unless asked for
            Sonar.tell([{prog:"early",ip:"192.0.2.9",ports:[443]}])
            if (Sonar.lastNotice) return
            toggle.toggled()
            if (!toggle.checked) return
            toggle.toggled()
            const fresh = [{prog:"test",ip:"192.0.2.1",ports:[443]}]
            Sonar.parse(JSON.stringify({hosts:fresh, fresh:fresh}))
            if (Config.sonarNewHosts || Sonar.lastNotice || Sonar.hosts.length !== 1) return
            ZoriaFs.runSonarCmd("unmute")
            if (!toggle.checked) return
            ZoriaFs.runSonarCmd("mute")
            if (toggle.checked) return
            toggle.toggled()
            Sonar.tell(fresh)
            console.log("switch and cli ok")
        }
    }
    Timer {
        interval: 1800
        running: true
        onTriggered: {
            if (!Config.sonarNewHosts && Sonar.lastNotice > 0) console.log("action ok")
            Qt.quit()
        }
    }
}
""")
            env = dict(PATH=tmp+":"+os.environ["PATH"], HOME=tmp, XDG_RUNTIME_DIR=tmp,
                       QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                       QT_FORCE_STDERR_LOGGING="1", DBUS_SESSION_BUS_ADDRESS="disabled:",
                       ZORIA_TEST="1", ZORIA_NO_FS="1")
            result = subprocess.run(["qs", "--no-color", "-p", tmp], env=env, cwd=tmp,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=12)
            self.assertIn("switch and cli ok", result.stdout, result.stdout[-1600:])
            self.assertIn("action ok", result.stdout, result.stdout[-1600:])
            self.assertEqual((root / "notices").read_text().count("mute=Mute FATHOM"),1)
            saved = next(root.rglob("settings.json"))
            self.assertIs(json.loads(saved.read_text())["config.sonarNewHosts"], False)


if __name__ == "__main__":
    unittest.main()
