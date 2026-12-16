"""Private state and synthetic calendar responses. No network or personal data."""
import datetime
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/calendar-sync.sh"
LINK = "webcal://example.invalid/team.ics?token=private123"


class CalendarSync(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        home = self.home = Path(folder.name)
        self.feeds = home / "feeds"
        self.env = dict(PATH=str(home)+":"+os.environ["PATH"], HOME=str(home), XDG_RUNTIME_DIR=str(home),
                        LANG="C.UTF-8", QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                        REVISH_TEST="1", DBUS_SESSION_BUS_ADDRESS="disabled:", TZ="Europe/Warsaw")
        self.response = home / "fixture"
        today = datetime.date.today()
        self.data = ("BEGIN:VCALENDAR\r\nVERSION:2.0\r\nX-WR-CALNAME:Work\r\nBEGIN:VEVENT\r\nUID:1\r\n"
                     f"DTSTART;VALUE=DATE:{today:%Y%m%d}\r\nSUMMARY:Meeting\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n")
        self.response.write_bytes(self.data.encode())
        curl = home / "curl"
        curl.write_text('''#!/bin/sh
set -eu
echo "$*" > "$HOME/args"
cat > "$HOME/request"
while [ "$1" != --output ]; do shift; done
cp "$HOME/fixture" "$2"
printf 200
''')
        curl.chmod(0o755)

    def call(self, *args, url="", code=0):
        r = subprocess.run(["sh", SCRIPT, self.feeds, *args], input=url+"\n", env=self.env,
                           capture_output=True, text=True, timeout=5)
        self.assertEqual(r.returncode, code, r.stderr)
        self.assertNotIn("private123", r.stdout+r.stderr)

    def test_subscriptions(self):
        self.call("add", url=LINK)
        self.assertEqual((self.home/"request").read_text(), 'url = "' + LINK.replace("webcal:", "https:") + '"\n')
        self.assertNotIn("private123", (self.home/"args").read_text())
        index = self.home / "feeds.index"
        self.assertNotIn("private123", index.read_text())
        key = index.read_text().split("\t")[0]
        self.assertEqual((self.feeds/(key+".url")).stat().st_mode & 0o777, 0o600)
        self.call("add", url=LINK)
        self.assertEqual(len(index.read_text().splitlines()), 1)
        self.call("add", url="https://another.invalid/b")
        self.assertEqual(len(index.read_text().splitlines()), 2)
        self.call("remove", "../bad", code=2)
        self.call("remove", key)
        self.assertNotIn(key, index.read_text())
        self.assertEqual(len(list(self.feeds.glob("*.ics"))), 1)
        self.assertFalse((self.feeds/(key+".url")).exists())

    def test_failed_sync_keeps_snapshot(self):
        self.call("add", url=LINK)
        saved = next(self.feeds.glob("*.ics"))
        for bad in ["<html>login</html>", "BEGIN:VCALENDAR\nBEGIN:VEVENT\nEND:VCALENDAR\n", ""]:
            self.response.write_text(bad)
            self.call("sync", code=5)
            self.assertEqual(saved.read_bytes(), self.data.encode())
            self.assertTrue(saved.with_suffix(".failed").exists())
        self.response.unlink()
        self.call("sync", code=5)
        self.assertEqual(saved.read_bytes(), self.data.encode())
        self.response.write_text(self.data.replace("Meeting","Review"))
        self.call("sync")
        self.assertIn("Review", saved.read_text())
        self.assertFalse(saved.with_suffix(".failed").exists())

    def test_reject_invalid_url(self):
        for addr in ["http://localhost", "file:///tmp/x", 'https://x/"', "https://a@b", "https://a/ b", "https://"]:
            self.call("add", url=addr, code=2)
        self.assertFalse((self.home/"request").exists())

    @unittest.skipUnless(shutil.which("qs") and (ROOT/"bin/revish-helper").is_file(), "needs built shell")
    def test_ui(self):
        for name in ("config","components","modules","services"):
            shutil.copytree(ROOT/name, self.home/name)
        for name in ("scripts","bin","assets","presets"):
            (self.home/name).symlink_to(ROOT/name)
        (self.home/"shell.qml").write_text('''import QtQuick
import Quickshell
import qs.services
import qs.config
import qs.modules.settings
ShellRoot {
    FloatingWindow {
        visible: true; implicitWidth: 700; implicitHeight: 450
        SettingRow { id: row; width: 680; item: Settings.schema.find(i => i.key === "calendarSources") }
    }
    Timer {
        interval: 150; repeat: true; running: true
        property int tick: 0
        property int stage: 0
        onTriggered: {
            if (++tick > 55) { console.log("timeout", stage, Agenda.syncError, Agenda.feeds.length, Agenda.error); Qt.quit(); return }
            if (!Settings.loaded || Agenda.syncing) return
            if (stage === 0) {
                Agenda.updateFeeds("add", "webcal://example.invalid/team.ics?token=private123")
                stage++
            } else if (stage === 1 && Agenda.events.some(e => e.title === "Meeting")) {
                console.log("loaded calendar", row.height)
                Agenda.updateFeeds("remove", Agenda.feeds[0].id)
                stage++
            } else if (stage === 2 && !Agenda.feeds.length && !Agenda.events.length) {
                console.log("removed calendar")
                Qt.quit()
            }
        }
    }
}
''')
        r = subprocess.run(["qs","--no-color","-p",self.home], env=self.env, cwd=self.home, text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=24)
        self.assertNotIn("private123", r.stdout)
        self.assertIn("loaded calendar",r.stdout,r.stdout[-1800:])
        self.assertIn("removed calendar",r.stdout)
        self.assertNotRegex(r.stdout,r"(Agenda|CalendarFeeds|SettingRow)\.qml.*(Error|Binding loop)")


if __name__ == "__main__":
    unittest.main()
