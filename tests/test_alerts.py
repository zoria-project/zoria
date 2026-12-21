"""The critical warnings' probe, `zoria-helper alerts` (tools/helper/alerts.cpp): disks, failing drives (UDisks2's
answer, as busctl gives it), out-of-memory kills and failed services. busctl, systemctl and journalctl are stand-ins on
the test's own PATH; the disks and /proc/vmstat are the test's (ZORIA_ALERTS_MOUNTS, ZORIA_ALERTS_VMSTAT)."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/zoria-helper"
sys.path.insert(0, str(ROOT / "tests/shim"))
from _helper import build, call  # noqa: E402

UDISKS = {"type": "a{oa{sa{sv}}}", "data": [{
    "/org/freedesktop/UDisks2/drives/Good_SSD": {
        "org.freedesktop.UDisks2.Drive": {"Model": {"type": "s", "data": "Good SSD"}},
        "org.freedesktop.UDisks2.Drive.Ata": {"SmartFailing": {"type": "b", "data": False}}},
    "/org/freedesktop/UDisks2/drives/Old_HDD": {
        "org.freedesktop.UDisks2.Drive": {"Model": {"type": "s", "data": "Old HDD "}},
        "org.freedesktop.UDisks2.Drive.Ata": {"SmartFailing": {"type": "b", "data": True}}},
    "/org/freedesktop/UDisks2/drives/Hot_NVMe": {
        "org.freedesktop.UDisks2.Drive": {"Model": {"type": "s", "data": ""}, "Id": {"type": "s", "data": "Hot-NVMe-1"}},
        "org.freedesktop.UDisks2.NVMe.Controller": {"SmartCriticalWarning": {"type": "as", "data": ["temperature", "spare"]}}},
    "/org/freedesktop/UDisks2/block_devices/sda": {"org.freedesktop.UDisks2.Block": {}},
}]}


class Probe(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build()

    def run_probe(self, tmp, programs, vmstat="nr_free_pages 1\noom_kill 3\n"):
        bin_dir = Path(tmp) / "bin"
        bin_dir.mkdir()
        for name, body in programs.items():
            (bin_dir / name).write_text("#!/bin/sh\n" + body + "\n")
            (bin_dir / name).chmod(0o755)
        (Path(tmp) / "vmstat").write_text(vmstat)
        env = {"PATH": f"{bin_dir}:/usr/bin:/bin", "HOME": tmp, "ZORIA_ALERTS_MOUNTS": tmp, "ZORIA_ALERTS_VMSTAT": str(Path(tmp) / "vmstat")}
        r = subprocess.run([str(HELPER), "alerts"], env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)

    def test_failing_drives_are_read_from_udisks(self):
        got = call("alerts.smart_from", UDISKS)
        self.assertEqual(sorted((d["model"], d["reason"]) for d in got),
                         [("Hot-NVMe-1", "critical warning: temperature, spare"), ("Old HDD", "SMART says the drive is failing")])

    def test_the_probe_reports_disks_kills_and_failed_services(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = self.run_probe(tmp, {
                "busctl": "cat <<'J'\n" + json.dumps(UDISKS) + "\nJ",
                "systemctl": 'case "$*" in *--user*) echo "pipewire.service loaded failed failed PipeWire"; echo "run-p1-i2.scope loaded failed failed a test";; '
                             '*) echo "● backup.service loaded failed failed Backup"; echo "nfs.mount loaded failed failed NFS";; esac',
                "journalctl": 'echo "Out of memory: Killed process 4242 (chromium) total-vm:1kB"; echo "Out of memory: Killed process 77 (blender) x"'})
        self.assertEqual([d["path"] for d in out["disks"]], [tmp])
        self.assertTrue(0 <= out["disks"][0]["used"] <= 1)
        self.assertTrue(out["smartAvailable"])
        self.assertEqual(len(out["smart"]), 2)
        self.assertEqual((out["oomKills"], out["oomVictim"]), (3, "blender"))        # the last one the kernel stopped
        self.assertEqual(out["failed"], {"system": ["backup.service", "nfs.mount"], "user": ["pipewire.service"]})

    def test_nothing_to_ask_is_no_warning(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = self.run_probe(tmp, {"busctl": "exit 1", "systemctl": "exit 0", "journalctl": "exit 1"}, vmstat="oom_kill 0\n")
        self.assertEqual((out["smart"], out["smartAvailable"], out["oomKills"], out["oomVictim"]), ([], False, 0, ""))
        self.assertEqual(out["failed"], {"system": [], "user": []})


class Wiring(unittest.TestCase):
    def test_the_bar_the_cards_and_the_settings_know_the_warnings(self):
        read = lambda p: (ROOT / p).read_text()
        self.assertRegex(read("modules/bar/Bar.qml"), r"AlertChip \{[^}]*\}")      # with its island group since the islands (7.x)
        self.assertIn("model: Alerts.shown", read("modules/notifications/Popups.qml"))
        self.assertIn('[Quickshell.shellPath("bin/zoria-helper"), "alerts"]', read("services/Alerts.qml"))
        settings = read("services/Settings.qml")
        for key in ("alertsEnabled", "alertBattery", "alertDisk", "alertTemp", "alertSmart", "alertOom", "alertUnits"):
            self.assertRegex(settings, rf'group: "ALERTS", target: "config", key: "{key}".*noPreset: true')
            self.assertIn(f"property ", read("config/Config.qml").split(key)[0][-40:])
        self.assertIn('"ALERTS"', read("modules/settings/settingsPages.js"))


if __name__ == "__main__":
    unittest.main()
