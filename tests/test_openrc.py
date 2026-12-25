"""The desktop without systemd (scripts/system.sh, audio-start.sh, crontab.sh, session-common.sh, the helper, cron.js): OpenRC
and elogind are stand-ins that write down what they were asked. PATH holds nothing but the stand-ins and a few plain tools,
so nothing here can reach the real loginctl, pkexec or crontab. RC_ROOT=1, inside a private view of the files with OpenRC in
it, also asks the real rc-status."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CRON = (ROOT / "services/cron.js").read_text().replace(".pragma library", "")
PLAIN = ("sh", "id", "cat", "awk", "grep", "tail", "sleep", "dirname", "mkdir", "stat", "date", "mv", "touch")
ELSEWHERE = ("/var/log/syslog", "/var/log/everything/current", "/var/log/everything.log")


class Rc(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.d = Path(tmp.name)
        self.bin = self.d / "bin"
        self.bin.mkdir()
        for tool in PLAIN:
            (self.bin / tool).symlink_to(shutil.which(tool))
        self.env = {"PATH": str(self.bin), "HOME": str(self.d), "XDG_RUNTIME_DIR": str(self.d), "ZORIA_INIT": "openrc",
                    "ZORIA_SYSLOG": str(self.d / "messages")}

    def stub(self, name, body="exit 0"):
        (self.bin / name).write_text(f'#!/bin/sh\necho "{name} $*" >> "{self.d}/asked"\n{body}\n')
        (self.bin / name).chmod(0o755)

    def asked(self):
        p = self.d / "asked"
        return p.read_text().splitlines() if p.exists() else []

    def script(self, name, *args, **env):
        return subprocess.run([str(self.bin / "sh"), str(ROOT / "scripts" / name), *args], env={**self.env, **env}, capture_output=True, text=True, timeout=30)

    def helper(self, *args):
        r = subprocess.run([str(ROOT / "bin/zoria-helper"), *args], capture_output=True, text=True, timeout=30,
                           env={**self.env, "ZORIA_ALERTS_MOUNTS": str(self.d), "ZORIA_ALERTS_VMSTAT": str(self.d / "vmstat")})
        return json.loads(r.stdout)

    def test_the_scripts_leave_path_alone(self):
        for name in ("system.sh", "audio-start.sh", "crontab.sh"):
            self.assertNotRegex((ROOT / "scripts" / name).read_text(), r"(?m)^\s*(export )?PATH=", name)

    # ---- power
    def test_power_goes_to_whoever_starts_the_machine(self):
        for s in ("systemctl", "loginctl", "pkexec"):
            self.stub(s)
        four = ("suspend", "hibernate", "reboot", "poweroff")
        for what in four:
            self.script("system.sh", what)
            self.script("system.sh", what, ZORIA_INIT="systemd")
        self.assertEqual(self.asked(), [f"{t} {w}" for w in four for t in ("loginctl", "systemctl")])

    def test_without_elogind_the_password_is_asked(self):
        self.stub("pkexec")
        self.script("system.sh", "poweroff")
        self.assertEqual(self.asked(), ["pkexec poweroff"])

    def test_sleep_is_held_off_by_elogind(self):
        self.stub("elogind-inhibit")
        self.stub("systemd-inhibit")
        self.script("system.sh", "inhibit", "--what=idle", "sleep", "1")
        self.script("system.sh", "inhibit", "--what=idle", "sleep", "1", ZORIA_INIT="systemd")
        self.assertEqual(self.asked(), ["elogind-inhibit --what=idle sleep 1", "systemd-inhibit --what=idle sleep 1"])

    def test_whether_it_can_hibernate(self):
        for tool in ("dbus-send", "busctl"):                       # busctl is not in every distribution: dbus-send answers too
            self.stub(tool, """echo '   string "yes"'""")
            self.assertEqual(self.script("system.sh", "can-hibernate").stdout.strip(), "yes", tool)
        self.stub("busctl", "exit 1")
        self.assertEqual(self.script("system.sh", "can-hibernate").stdout.strip(), "no")

    # ---- what went wrong
    def test_the_log_is_the_loggers_file(self):
        self.stub("journalctl")
        self.stub("dmesg")
        if not any(Path(p).exists() for p in ELSEWHERE):
            self.assertIn("no system log file", self.script("system.sh", "errors").stdout)
        (self.d / "messages").write_text("a: all is well\nb: disk error on sda\nc: terrorize\n")
        self.assertEqual(self.script("system.sh", "errors").stdout, "b: disk error on sda\n")
        self.assertFalse([a for a in self.asked() if a.startswith("journalctl")])

    def test_crashed_services_become_alerts(self):
        self.stub("systemctl", "echo 'x.service loaded failed failed x'")
        self.stub("rc-status", 'case "$*" in *--user*) echo pipewire;; *) echo sshd; echo cronie;; esac')
        self.stub("dmesg", 'echo "Out of memory: Killed process 77 (blender) x"')
        self.stub("busctl", "exit 1")
        (self.d / "vmstat").write_text("oom_kill 2\n")
        got = self.helper("alerts")
        self.assertEqual((got["failed"], got["oomVictim"]), ({"system": ["sshd", "cronie"], "user": ["pipewire"]}, "blender"))
        self.assertFalse([a for a in self.asked() if a.startswith("systemctl")])
        self.stub("rc-status", "exit 1")                             # nothing crashed
        self.assertEqual(self.helper("alerts")["failed"], {"system": [], "user": []})

    # ---- sound and the session
    def test_sound_is_started_once(self):
        self.stub("pgrep", f'[ -e "{self.d}/on" ]')
        self.stub("rc-service")
        self.stub("pipewire")
        self.script("audio-start.sh")
        starts = [f"rc-service --user {s} start" for s in ("pipewire", "pipewire-pulse", "wireplumber")]
        self.assertEqual([a for a in self.asked() if a.endswith(" start")], starts)
        (self.d / "on").touch()
        (self.d / "asked").unlink()
        self.script("audio-start.sh")
        self.assertFalse([a for a in self.asked() if a.endswith(" start")])

    def test_the_session_speaks_to_the_bus_and_never_to_systemd(self):
        for s in ("systemctl", "dbus-send", "dbus-update-activation-environment"):
            self.stub(s)
        r = subprocess.run([str(self.bin / "sh"), "-c", '. "$1/scripts/session-common.sh"; zoria_ssh_agent; zoria_publish WAYLAND_DISPLAY NOT_SET', "sh", str(ROOT)],
                           env={**self.env, "ZORIA_BASE_CONFIG_HOME": str(self.d), "WAYLAND_DISPLAY": "wayland-9", "SSH_AUTH_SOCK": "/there"},
                           capture_output=True, text=True, timeout=30)
        self.assertEqual(r.stderr, "")
        self.assertEqual(self.asked()[0], "dbus-update-activation-environment WAYLAND_DISPLAY")
        self.assertIn("StartServiceByName string:org.freedesktop.impl.portal.desktop.zoria", self.asked()[1])
        self.assertEqual(len(self.asked()), 2)

    # ---- ALMANAC on cron
    @unittest.skipUnless(shutil.which("node"), "node is not here")
    def test_a_schedule_in_crons_words(self):
        want = {"daily": "@daily", "hourly": "@hourly", "@reboot": "@reboot", "Mon..Fri 09:00": "0 9 * * 1-5", "*-*-* 18:30": "30 18 * * *",
                "Mon *-*-* 09:00": "0 9 * * 1", "Sat,Sun 10:05": "5 10 * * 6,0", "Fri..Mon 7:00": "0 7 * * 5-6,0-1", "*-*-01 00:00:00": "0 0 1 * *",
                "*-12-24 18:00": "0 18 24 12 *", "every 15min": "*/15 * * * *", "every 1h": "0 * * * *", "every 2 hours": "0 */2 * * *",
                "every 120min": "0 */2 * * *", "every 1 day": "0 0 * * *", "5 4 * * mon": "5 4 * * mon", "*/10 * * * *": "*/10 * * * *",
                # what cron cannot say is refused, never guessed
                "every 7min": "", "every 90min": "", "every 0min": "", "25:00": "", "Mon *-*-13 09:00": "", "*-13-01": "",
                "2027-01-01 09:00": "", "soon": "", "": "", "a b c d e": ""}
        out = subprocess.run(["node", "-e", CRON + f"console.log(JSON.stringify({json.dumps(list(want))}.map(cron)))"], capture_output=True, text=True, check=True, timeout=30)
        self.assertEqual(dict(zip(want, json.loads(out.stdout))), want)

    @unittest.skipUnless(shutil.which("node"), "node is not here")
    def test_a_line_is_added_seen_and_taken_out(self):
        table = self.d / "table"
        self.stub("crontab", f'case "$1" in -l) [ -e "{table}" ] && cat "{table}" || {{ echo "no crontab for tester" >&2; exit 1; }};; '
                             f'-) cat > "{table}.new"; mv "{table}.new" "{table}";; esac')
        line = subprocess.run(["node", "-e", CRON + r'process.stdout.write(line("backup", "every night", "*-*-* 02:00", "tar c \"$HOME/a b\" > /x/$(date +%F).tar"))'],
                              capture_output=True, text=True, check=True, timeout=30).stdout
        self.assertEqual(line, '# ZORIA: backup — every night\n0 2 * * * tar c "$HOME/a b" > /x/$(date +\\%F).tar\n')
        self.assertEqual(self.script("crontab.sh", "add", "backup", line).returncode, 0)            # the first crontab ever
        self.assertEqual(table.read_text(), line)
        mine = "MAILTO=me\n# mine\n*/5 * * * * echo 'a\\b'  two\n"
        table.write_text(mine + line)
        r = self.script("crontab.sh", "add", "backup", line)
        self.assertEqual((r.returncode, r.stdout), (1, "backup is there already\n"))
        self.assertEqual(self.script("crontab.sh", "add", "back", "# ZORIA: back\n@daily true\n").returncode, 0)      # a name inside a name is another
        rows = self.helper("sched")
        self.assertEqual((rows["init"], rows["crontab"], rows["user"], rows["system"]), ("openrc", True, [], []))
        self.assertEqual([(c["name"], c["when"]) for c in rows["cron"]], [("", "*/5 * * * *"), ("backup — every night", "0 2 * * *"), ("back", "@daily")])
        for c in rows["cron"][1:]:
            self.assertEqual(self.script("crontab.sh", "remove", c["line"]).stdout, "removed\n")
        self.assertEqual(table.read_text(), mine)
        self.assertEqual(self.script("crontab.sh", "remove", "0 0 * * * gone").returncode, 1)
        self.assertEqual(table.read_text(), mine)

    def test_a_crontab_that_cannot_be_read_is_not_written(self):
        self.stub("crontab", f'[ "$1" = - ] && touch "{self.d}/written"; echo "you are not allowed to use this program" >&2; exit 1')
        r = self.script("crontab.sh", "add", "x", "# ZORIA: x\n@daily true\n")
        self.assertEqual(r.returncode, 1)
        self.assertIn("could not be read", r.stdout)
        self.assertFalse((self.d / "written").exists())

    # ---- nothing goes past the one door
    def test_only_these_places_speak_to_systemd(self):
        known = {"services/Sched.qml", "services/SleepLock.qml", "scripts/system.sh", "scripts/session-common.sh", "scripts/session.sh",
                 "scripts/labwc-session.sh", "greeter/shell.qml", "greeter/start.sh", "scripts/selfcheck.sh", "scripts/install-greeter.sh", "tools/helper/alerts.cpp",
                 "tools/helper/common.cpp", "tools/helper/common.hpp", "tools/helper/labwc.cpp", "tools/helper/settings.cpp", "tools/helper/system.cpp",
                 "scripts/fix-shortcuts.sh"}                         # Plasma's own
        spoken = set()
        for top in ("modules", "services", "components", "config", "scripts", "greeter", "tools/helper"):
            for p in (ROOT / top).rglob("*"):
                if p.suffix in (".qml", ".js", ".sh", ".cpp", ".hpp") and any(w in p.read_text() for w in ("systemctl", "systemd-inhibit", "timedatectl", "localectl")):
                    spoken.add(str(p.relative_to(ROOT)))
        self.assertEqual(sorted(p for p in spoken - known if not p.startswith(("services/admin/", "services/Admin.qml"))), [])      # the old panel, only without SYSADMIN

    # ---- the real thing
    @unittest.skipUnless(os.environ.get("RC_ROOT"), "RC_ROOT: no OpenRC here")
    def test_the_real_openrc(self):
        self.assertFalse(Path("/run/systemd/system").exists())
        for args in (["rc-status", "--crashed"], ["rc-status", "--user", "--crashed"]):
            r = subprocess.run(args, capture_output=True, text=True, timeout=20)
            self.assertNotIn("nrecognized", r.stderr + r.stdout, args)
        out = subprocess.run([str(ROOT / "bin/zoria-helper"), "alerts"], capture_output=True, text=True, timeout=30).stdout
        self.assertEqual(json.loads(out)["failed"], {"system": [], "user": []})


if __name__ == "__main__":
    unittest.main()
