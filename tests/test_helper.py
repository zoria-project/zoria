"""The resident helper (tools/helper, bin/zoria-helper): the window scanner, SONAR, Wayfire's IPC and the idle
supervisor, in C++ so that no Python process sits in a session. What it reads, what it sends to each compositor, what it
refuses, how it is wired. The live paths run in private sessions (tests/scanner.py, tests/sonar_panel.py)."""
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/zoria-helper"
CLK = os.sysconf("SC_CLK_TCK")
PAGE = os.sysconf("SC_PAGE_SIZE")


def setUpModule():
    subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True)


def helper(*args, stdin="", env=None, ok=True):
    r = subprocess.run([str(HELPER), *map(str, args)], input=stdin, capture_output=True, text=True, timeout=30,
                       env={**os.environ, **(env or {})})
    if ok:
        assert r.returncode == 0, (args, r.stderr)
    return r


def jhelper(*args, **kw):
    return json.loads(helper(*args, **kw).stdout)


def read(path):
    return (ROOT / path).read_text()


def stat_line(pid, comm, ppid, ticks, start):
    rest = ["S", ppid, 1, 1, 0, -1, 0, 0, 0, 0, 0, ticks, 0, 0, 0, 20, 0, 1, 0, start]
    return f"{pid} ({comm}) " + " ".join(str(x) for x in rest) + " 0 0\n"


def fake_proc(table, uid=None):
    """table: pid -> (comm, ppid, ticks, start, resident pages, shared pages[, cmdline])"""
    d = tempfile.mkdtemp()
    for pid, row in table.items():
        comm, ppid, ticks, start, res, shared = row[:6]
        os.makedirs(f"{d}/{pid}")
        Path(f"{d}/{pid}/stat").write_text(stat_line(pid, comm, ppid, ticks, start))
        Path(f"{d}/{pid}/statm").write_text(f"1000 {res} {shared} 1 0 1 0\n")
        Path(f"{d}/{pid}/cmdline").write_bytes((row[6] if len(row) > 6 else comm).encode() + b"\0")
        Path(f"{d}/{pid}/status").write_text(f"Name:\t{comm}\nUid:\t{os.getuid() if uid is None else uid}\t0\t0\t0\n")
    Path(f"{d}/stat").write_text("cpu 1 2 3\nbtime 1000\n")
    os.makedirs(f"{d}/self")
    return d


class Scanner(unittest.TestCase):
    def test_a_window_costs_its_whole_tree(self):
        table = {10: ("firefox", 1, 100, 500, 300, 100), 11: ("Web Content (x)", 10, 50, 600, 200, 50),
                 12: ("Isolated", 11, 25, 700, 100, 20), 20: ("foot", 1, 5, 800, 30, 10)}
        d = fake_proc(table)
        Path(f"{d}/ss.txt").write_text('tcp 0 0 1:2 3:4 users:(("Web Content",pid=11,fd=4))\n' * 3)
        first = jhelper("scan", "load", d, 10)
        self.assertIsNone(first["cpu"])                 # one reading is not enough to tell
        self.assertEqual((first["procs"], first["conns"]), (3, 3))
        self.assertEqual(first["mem"], (200 + 150 + 80) * PAGE)      # private only: resident minus shared
        before = fake_proc({10: ("firefox", 1, 100 - CLK, 500, 1, 0), 11: ("Web Content", 10, 50, 600, 1, 0), 12: ("Isolated", 11, 25, 700, 1, 0)})
        self.assertEqual(jhelper("scan", "load", d, 10, "--prev", before)["cpu"], 100.0)   # one core's worth in a second
        self.assertEqual(jhelper("scan", "load", d, 99)["procs"], 0)

    def test_names_find_every_instance(self):
        d = fake_proc({30: ("foot", 1, 1, 100, 10, 1), 31: ("sh", 30, 1, 110, 10, 1), 40: ("foot", 1, 1, 50, 10, 1),
                       50: ("dolphin", 1, 1, 10, 10, 1), 60: ("MainThrd", 1, 1, 10, 10, 1, "/opt/game/bin/game")})
        m = jhelper("scan", "names", d, "foot", "org.kde.dolphin", "nothing", "game")
        self.assertEqual(m["foot"], [40, 30])           # oldest first
        self.assertEqual(m["org.kde.dolphin"], [50])
        self.assertEqual(m["game"], [60])               # by its command when its name is a thread's
        self.assertNotIn("nothing", m)

    MONS = [{"id": 0, "name": "DP-1", "x": 0, "y": 0, "width": 1920, "height": 1080, "focused": False,
             "activeWorkspace": {"id": 1}, "specialWorkspace": {"name": ""}},
            {"id": 1, "name": "DP-2", "x": 1920, "y": 0, "width": 2560, "height": 1440, "scale": 1.25, "focused": True,
             "activeWorkspace": {"id": 5}, "specialWorkspace": {"name": ""}}]

    def client(self, addr, mon, ws, x, y, **kw):
        return dict({"address": addr, "mapped": True, "hidden": False, "at": [x, y], "size": [400, 300], "monitor": mon,
                     "workspace": {"id": ws, "name": str(ws)}, "class": "foot", "title": "t", "pid": 9,
                     "floating": False, "pinned": False, "focusHistoryID": 3, "fullscreen": 0}, **kw)

    def test_hyprland_windows_in_front_relative_to_their_screen(self):
        clients = [self.client("0xa", 0, 1, 10, 20), self.client("0xb", 1, 5, 2000, 50, focusHistoryID=0),
                   self.client("0xc", 1, 6, 2000, 50), self.client("0xd", 0, 3, 5, 5, pinned=True),
                   self.client("0xe", 0, 1, 5, 5, hidden=True)]
        out = jhelper("scan", "windows", "hyprland", stdin=json.dumps({"clients": clients, "monitors": self.MONS}))
        wins = out["windows"]
        self.assertEqual([w["id"] for w in wins], ["0xa", "0xb", "0xd"])     # other workspace and hidden ones left out
        b = wins[1]
        self.assertEqual((b["output"], b["x"], b["y"], b["focused"]), ("DP-2", 80, 50, True))
        self.assertIsNone(b["above"])                   # Hyprland has no "always on top"
        self.assertEqual(out["focused"], "DP-2")

    def test_wayfire_windows_in_front_relative_to_their_output(self):
        outputs = [{"id": 1, "name": "HEADLESS-1", "geometry": {"x": 0, "y": 0, "width": 1280, "height": 720},
                    "workspace": {"x": 1, "y": 0, "grid_width": 2, "grid_height": 2}}]

        def view(i, x, **kw):
            return dict({"id": i, "pid": 5, "app-id": "foot", "title": "t", "role": "toplevel", "mapped": True,
                         "output-id": 1, "geometry": {"x": x, "y": 100, "width": 300, "height": 200}, "minimized": False,
                         "sticky": False, "tiled-edges": 0, "activated": False, "always-on-top": False}, **kw)
        views = [view(1, 100), view(2, 1400), view(3, 1400, sticky=True), view(4, 100, minimized=True),
                 view(5, 100, role="background"), view(6, 200, **{"always-on-top": True})]
        wins = jhelper("scan", "windows", "wayfire", stdin=json.dumps({"views": views, "outputs": outputs}))["windows"]
        self.assertEqual([w["id"] for w in wins], ["1", "3", "6"])
        self.assertEqual(wins[0]["ws"], 2)              # grid (1, 0) of a 2-wide grid
        self.assertTrue(wins[2]["above"])
        self.assertTrue(wins[0]["floating"])
        # which lies over which, for the ring under the pointer: always-on-top first, then the one raised last, whatever its size
        views = [view(1, 100, **{"last-focus-timestamp": 50}), view(2, 100, **{"last-focus-timestamp": 90}),
                 view(3, 100, **{"last-focus-timestamp": 10, "always-on-top": True})]
        wins = jhelper("scan", "windows", "wayfire", stdin=json.dumps({"views": views, "outputs": outputs}))["windows"]
        self.assertEqual({w["id"]: w["front"] for w in wins}, {"3": 0, "2": 1, "1": 2})

    def test_what_lies_under_a_carried_file(self):
        def under(x, y, backend="hyprland", **lists):
            return jhelper("carry", "under", backend, str(x), str(y), stdin=json.dumps(lists))
        clients = [self.client("0xa", 0, 1, 10, 20, title="below"), self.client("0xb", 0, 1, 100, 20, title="above", floating=True),
                   self.client("0xc", 1, 5, 2000, 50, title="other screen")]
        at = {"clients": clients, "monitors": self.MONS}
        self.assertEqual(under(150, 100, **at)["window"]["title"], "above")      # the one on top, not the one behind it
        self.assertEqual(under(50, 100, **at)["window"]["title"], "below")
        there = under(2100, 100, **at)                                           # places are the screen's own
        self.assertEqual((there["output"], there["x"], there["window"]["title"], there["window"]["x"]), ("DP-2", 180, "other screen", 80))
        self.assertEqual((under(700, 700, **at)["window"], under(700, 700, **at)["output"]), (None, self.MONS[0]["name"]))
        self.assertIsNone(under(1920 + 2100, 100, **at)["window"])               # past the edge of the scaled screen: nowhere
        self.assertEqual(under(1920 + 2100, 100, **at)["output"], "")
        out = under(300, 150, "wayfire", outputs=[{"id": 1, "name": "W", "geometry": {"x": 0, "y": 0, "width": 1280, "height": 720}, "workspace": {}}],
                    views=[{"id": 4, "role": "toplevel", "title": "t", "app-id": "foot", "output-id": 1, "geometry": {"x": 200, "y": 100, "width": 300, "height": 200}}])
        self.assertEqual((out["output"], out["window"]["app"], out["window"]["w"]), ("W", "foot", 300))

    def test_hyprland_windows_know_which_lies_over_which(self):
        monitors = [{"id": 0, "name": "DP-1", "x": 0, "y": 0, "width": 1280, "height": 720, "scale": 1, "activeWorkspace": {"id": 1}}]

        def client(a, history, **kw):
            return dict({"address": a, "mapped": True, "monitor": 0, "workspace": {"id": 1}, "class": "foot", "title": "t", "pid": 5,
                         "at": [0, 0], "size": [300, 200], "floating": False, "focusHistoryID": history}, **kw)
        clients = [client("tiled", 0), client("floating", 2, floating=True), client("older", 3, floating=True), client("pinned", 5, floating=True, pinned=True)]
        wins = jhelper("scan", "windows", "hyprland", stdin=json.dumps({"clients": clients, "monitors": monitors}))["windows"]
        self.assertEqual(sorted(wins, key=lambda w: w["front"])[0]["id"], "pinned")
        self.assertEqual([w["id"] for w in sorted(wins, key=lambda w: w["front"])], ["pinned", "floating", "older", "tiled"])

    def test_hyprland_gets_both_forms(self):
        self.assertEqual(jhelper("scan", "hypr-commands", "close", "0xa"),
                         [['hl.dsp.window.close({ window = "address:0xa" })', "closewindow", "address:0xa"]])
        self.assertEqual(jhelper("scan", "hypr-commands", "move", "0xa", "3")[0][1:], ["movetoworkspacesilent", "3,address:0xa"])
        self.assertEqual([c[1] for c in jhelper("scan", "hypr-commands", "pin", "0xa", "", "tiled")], ["togglefloating", "pin"])
        self.assertEqual([c[1] for c in jhelper("scan", "hypr-commands", "pin", "0xa", "", "floating")], ["pin"])
        self.assertEqual(jhelper("scan", "hypr-commands", "top", "0xa"), [])          # Hyprland has none

    def test_wayfire_calls(self):
        self.assertEqual(jhelper("scan", "wayfire-calls", "close", 7), [["window-rules/close-view", {"id": 7}]])
        self.assertEqual(jhelper("scan", "wayfire-calls", "pin", 7, "off"), [["wm-actions/set-sticky", {"view_id": 7, "state": False}]])
        self.assertEqual(jhelper("scan", "wayfire-calls", "top", 7, "on"), [["wm-actions/set-always-on-top", {"view_id": 7, "state": True}]])
        self.assertEqual(jhelper("scan", "wayfire-calls", "move", 7, "4", 2), [["vswitch/send-view", {"view-id": 7, "x": 1, "y": 1}]])

    def test_kill_refuses_what_is_not_yours_to_end(self):
        d = fake_proc({1: ("systemd", 0, 0, 0, 1, 0), 50: ("Hyprland", 1, 0, 0, 1, 0), 60: ("quickshell", 1, 0, 0, 1, 0),
                       65: ("Qs (ZORIA)", 1, 0, 0, 1, 0), 70: ("foot", 1, 0, 0, 1, 0), 80: ("foot", 1, 0, 0, 1, 0)})
        uid = os.getuid()
        for pid, me, want in ((1, 2, "no"), (50, 2, "no"), (60, 2, "no"), (65, 2, "no"), (70, 70, "no"), (99, 2, "no"), (80, 2, "yes")):
            self.assertEqual(helper("scan", "may-kill", d, pid, uid, me).stdout.strip(), want, pid)
        self.assertEqual(helper("scan", "may-kill", d, 80, uid + 1, 2).stdout.strip(), "no")      # another user's
        self.assertNotEqual(helper("scan", "kill", 1, ok=False).returncode, 0)                  # never pid 1


SS = """tcp   0 0 192.168.0.7:45454 160.79.104.10:443 users:(("claude",pid=10,fd=19))
\t cubic rto:257 rtt:56.867/5.285 bytes_sent:889832 bytes_acked:889833 bytes_received:56775 segs_out:904
tcp   0 0 192.168.0.7:45455 160.79.104.10:443 users:(("claude",pid=10,fd=20))
\t cubic rtt:30.1/2 bytes_acked:100 bytes_received:200
tcp   0 0 192.168.0.7:50123 192.168.0.20:445 users:(("MainThrd",pid=999999,fd=641))
\t bbr rtt:0.5/0.1 bytes_sent:10 bytes_received:20
udp   0 0 192.168.0.7:68 192.168.0.1:67
tcp   0 0 127.0.0.1:5000 127.0.0.1:6000 users:(("x",pid=3,fd=1))
tcp   0 0 [2a00::5]:5000 [2001:db8::1]:443 users:(("curl",pid=11,fd=3))
"""


class Sonar(unittest.TestCase):
    def test_sockets_with_round_trip_and_bytes(self):
        socks = jhelper("sonar", "parse", stdin=SS)
        self.assertEqual(len(socks), 6)
        a = socks[0]
        self.assertEqual((a["proto"], a["peer"], a["port"], a["users"], a["rtt"], a["sent"], a["recv"]),
                         ("tcp", "160.79.104.10", "443", [["claude", 10]], 56.867, 889832, 56775))
        self.assertEqual(socks[1]["sent"], 100)          # bytes_acked when there is no bytes_sent
        self.assertEqual(socks[3]["users"], [])          # another user's socket: no name
        self.assertEqual(socks[5]["peer"], "2001:db8::1")

    def test_the_map_groups_by_program_and_host(self):
        hosts = jhelper("sonar", "map", "192.168.0.0/24", stdin=SS)
        by = {(h["prog"], h["ip"]): h for h in hosts}
        self.assertNotIn(("x", "127.0.0.1"), by)        # this machine talking to itself
        claude = by[("claude", "160.79.104.10")]
        self.assertEqual((claude["conns"], claude["rtt"], claude["zone"], claude["service"]), (2, 30.1, "internet", "https"))
        self.assertEqual(by[("system", "192.168.0.1")]["zone"], "lan")
        self.assertTrue(by[("system", "192.168.0.1")]["system"])
        self.assertEqual(by[("curl", "2001:db8::1")]["zone"], "internet")

    def test_zones(self):
        for ip, nets, want in (("192.168.0.9", ["192.168.0.0/24"], "lan"), ("10.8.0.1", ["192.168.0.0/24"], "private"),
                               ("100.101.1.1", [], "private"), ("fe80::1", [], "private"), ("127.0.0.53", [], "local"),
                               ("::1", [], "local"), ("1.1.1.1", ["192.168.0.0/24"], "internet")):
            self.assertEqual(helper("sonar", "zone", ip, *nets).stdout.strip(), want, ip)

    def ufw(self, rules="", incoming="DROP", enabled="yes"):
        d = tempfile.mkdtemp()
        os.makedirs(f"{d}/etc/ufw")
        os.makedirs(f"{d}/etc/default")
        Path(f"{d}/etc/ufw/ufw.conf").write_text(f"ENABLED={enabled}\nLOGLEVEL=low\n")
        Path(f"{d}/etc/default/ufw").write_text(f'DEFAULT_INPUT_POLICY="{incoming}"\nDEFAULT_OUTPUT_POLICY="ACCEPT"\n')
        Path(f"{d}/etc/ufw/user.rules").write_text(rules)
        Path(f"{d}/etc/ufw/user6.rules").write_text("")
        return d

    RULES = ("### tuple ### allow tcp 22 0.0.0.0/0 any 0.0.0.0/0 in\n-A ufw-user-input -p tcp --dport 22 -j ACCEPT\n"
             "### tuple ### allow any 22000 0.0.0.0/0 any 192.168.0.0/24 in\n"
             "### tuple ### deny any any 185.12.4.9 any 0.0.0.0/0 out comment=" + "zoria-sonar".encode().hex() + "\n"
             "### tuple ### allow tcp 80,443 0.0.0.0/0 any 0.0.0.0/0 in_eth0\n")

    def test_the_firewall_as_its_files_say(self):
        fw = jhelper("sonar", "firewall", self.ufw(self.RULES))
        self.assertTrue(fw["present"] and fw["active"])
        self.assertEqual((fw["incoming"], fw["outgoing"]), ("deny", "allow"))
        self.assertEqual([r["text"] for r in fw["rules"]],
                         ["allow in 22/tcp", "allow in 22000 from 192.168.0.0/24", "deny out to 185.12.4.9", "allow in on eth0 80,443/tcp"])
        self.assertEqual(fw["blocked"], ["185.12.4.9"])
        self.assertFalse(jhelper("sonar", "firewall", "/nonexistent")["present"])

    def test_who_can_reach_what_listens(self):
        listen = ("tcp LISTEN 0 128 0.0.0.0:22 0.0.0.0:* users:((\"sshd\",pid=5,fd=3))\n"
                  "tcp LISTEN 0 128 127.0.0.1:631 0.0.0.0:*\n"
                  "udp UNCONN 0 0 0.0.0.0:22000 0.0.0.0:* users:((\"syncthing\",pid=6,fd=9))\n"
                  "udp UNCONN 0 0 0.0.0.0:54079 0.0.0.0:* users:((\"game\",pid=7,fd=1))\n"
                  "tcp LISTEN 0 128 *:1716 *:* users:((\"kdeconnectd\",pid=8,fd=2))\n")
        got = {(x["proto"], x["port"]): x["verdict"] for x in jhelper("sonar", "listening", self.ufw(self.RULES), stdin=listen)}
        self.assertEqual(got, {("tcp", 22): "open", ("tcp", 631): "local", ("udp", 22000): "limited", ("tcp", 1716): "denied"})
        got = {(x["proto"], x["port"]): x["verdict"] for x in jhelper("sonar", "listening", self.ufw(enabled="no"), stdin=listen)}
        self.assertEqual(got[("tcp", 1716)], "unguarded")

    def test_blocking_is_printed_never_run(self):
        cmds = jhelper("sonar", "block", "185.12.4.9", "2A00:0::1", env={"ZORIA_SONAR_ROOT": self.ufw()})
        self.assertEqual([c[1:] for c in cmds], [["prepend", "deny", "out", "to", "185.12.4.9", "comment", "zoria-sonar"],
                                                 ["prepend", "deny", "out", "to", "2a00::1", "comment", "zoria-sonar"]])
        both = jhelper("sonar", "block", "185.12.4.9", env={"ZORIA_SONAR_ROOT": self.ufw(incoming="ACCEPT")})
        self.assertEqual([c[3:5] for c in both], [["out", "to"], ["in", "from"]])     # a firewall that lets everything in
        self.assertEqual(jhelper("sonar", "unblock", "185.12.4.9", env={"ZORIA_SONAR_ROOT": self.ufw()})[0][1:],
                         ["delete", "deny", "out", "to", "185.12.4.9"])
        for bad in ("1.2.3.4; rm -rf /", "10.0.0.0/8", "any", "-h"):
            self.assertNotEqual(helper("sonar", "block", bad, ok=False).returncode, 0, bad)

    def test_new_hosts_are_told_once_and_not_on_the_first_look(self):
        state = tempfile.mkdtemp()
        ss = Path(state) / "ss.txt"
        env = {"XDG_STATE_HOME": state, "ZORIA_SONAR_SS": str(ss)}
        ss.write_text('tcp 0 0 10.0.0.2:1 93.184.216.34:443 users:(("curl",pid=11,fd=3))\n')
        self.assertEqual(jhelper("sonar", "check", env=env)["fresh"], [])          # the first look only learns
        ss.write_text('tcp 0 0 10.0.0.2:1 93.184.216.34:443 users:(("curl",pid=11,fd=3))\n'
                      'tcp 0 0 10.0.0.2:2 203.0.113.9:8443 users:(("curl",pid=11,fd=4))\n'
                      'tcp 0 0 10.0.0.2:3 203.0.113.9:443 users:(("firefox",pid=12,fd=4))\n'
                      'tcp 0 0 10.0.0.2:5 203.0.113.11:443 users:(("passt.avx2",pid=13,fd=4))\n'
                      'tcp 0 0 10.0.0.2:4 203.0.113.10:443\n')
        fresh = jhelper("sonar", "check", env=env)["fresh"]
        self.assertEqual([(f["prog"], f["ip"], f["ports"]) for f in fresh], [("curl", "203.0.113.9", ["8443"])])  # no browsers, no virtual machine's network, no strangers
        self.assertEqual(jhelper("sonar", "check", env=env)["fresh"], [])          # told once
        ss.write_text('tcp 0 0 10.0.0.2:2 198.51.100.7:22 users:(("curl",pid=11,fd=4))\n')
        helper("sonar", "quiet", "curl", env=env)
        self.assertEqual(jhelper("sonar", "check", env=env)["fresh"], [])          # silenced
        helper("sonar", "loud", "firefox", env=env)
        ss.write_text('tcp 0 0 10.0.0.2:3 198.51.100.8:443 users:(("firefox",pid=12,fd=4))\n')
        self.assertEqual(len(jhelper("sonar", "check", env=env)["fresh"]), 1)      # asked for
        self.assertTrue(read_state := (Path(state) / "zoria/sonar.tsv").read_text())
        self.assertIn("quiet\tcurl", read_state)


class Jobs(unittest.TestCase):
    """zoria-helper jobs: the builds and virtual machines that run, for the launcher's > jobs"""

    def test_builds_and_machines(self):
        z = "\0"
        d = fake_proc({
            10: ("makepkg", 1, 100, 500, 300, 100, z.join(("/usr/bin/bash", "/usr/bin/makepkg", "-f"))),
            11: ("ninja", 10, 50, 600, 200, 50, "ninja"),                                       # part of that makepkg
            20: ("cargo", 1, 10, 700, 400, 100, z.join(("cargo", "+nightly", "--locked", "build"))),
            21: ("cargo", 1, 10, 710, 400, 100, z.join(("cargo", "run"))),                      # a program that runs, not a build
            30: ("make", 5, 10, 800, 100, 50, "make"), 5: ("sh", 1, 1, 790, 10, 5, "sh"),        # the shell's own job
            41: ("windows", 40, 900, 900, 5000, 4000, z.join(("qemu-system-x86_64", "-smp", "4,cores=4", "-name", "Windows,process=windows", "-drive", "file=/storage/data.img,if=none"))),
            40: ("conmon", 1, 1, 890, 10, 5, z.join(("/usr/bin/conmon", "-c", "abc", "-n", "WinBoat"))),
            50: ("qemu-system-x86", 1, 1, 950, 10, 5, z.join(("/usr/bin/qemu-system-x86_64", "-name", "guest=dev,debug-threads=on", "-smp", "cpus=2", "-drive", "file=/vm/dev.img"))),
            60: ("vim", 1, 1, 960, 10, 5, z.join(("vim", "Makefile")))})
        repo = Path(tempfile.mkdtemp()) / "thing"
        (repo / ".git").mkdir(parents=True)
        (repo / "sub").mkdir()
        log = repo / "log"
        log.write_bytes(b"\x1b[32m   Compiling\x1b[0m a\n 10%\r 50%\r 90%\r\nlast line\n")
        os.symlink(repo / "sub", f"{d}/20/cwd")
        os.makedirs(f"{d}/20/fd")
        os.symlink(log, f"{d}/20/fd/1")
        os.makedirs(f"{d}/10/fd")
        os.symlink("pipe:[123]", f"{d}/10/fd/1")
        out = jhelper("jobs", "20", "--skip", "5", env={"ZORIA_PROC": d})
        self.assertEqual([(j["pid"], j["kind"], j["name"]) for j in out["jobs"]],
                         [(10, "build", "makepkg"), (20, "build", "cargo build"), (41, "vm", "WinBoat"), (50, "vm", "dev")])
        makepkg, cargo, boat, dev = out["jobs"]
        self.assertEqual((cargo["project"], cargo["cwd"]), ("thing", str(repo)))
        page = os.sysconf("SC_PAGESIZE")
        self.assertEqual((makepkg["mem"], makepkg["ticks"]), (350 * page, 150))                  # with everything it started
        self.assertEqual((boat["project"], boat["cores"], boat["disk"], boat["mem"]), ("Windows", 4, "", 5000 * page))
        self.assertEqual((dev["cores"], dev["disk"]), (2, "/vm/dev.img"))
        self.assertEqual((out["hasTail"], out["tail"]), (True, "   Compiling a\n 90%\nlast line"))
        self.assertFalse(jhelper("jobs", "10", env={"ZORIA_PROC": d})["hasTail"])                # a pipe is nobody else's to read
        os.makedirs(f"{d}/5/fd")
        os.symlink(log, f"{d}/5/fd/1")
        self.assertTrue(jhelper("jobs", "30", env={"ZORIA_PROC": d})["hasTail"])                 # but the shell above it writes to a file


    def test_a_package_manager_in_a_container(self):
        z, cid = "\0", "ad96" * 16
        alm = z.join(("alm", "--base", "--oneshot", "llvm-core/clang", "llvm-core/llvm"))
        conmon = ("/usr/bin/conmon", "-c", cid, "-n", "box", "-l")
        d = fake_proc({
            40: ("conmon", 1, 1, 800, 10, 5, z.join((*conmon, "journald"))), 41: ("bash", 40, 1, 810, 10, 5, z.join(("bash", "/share/step.sh"))),
            42: ("alm", 41, 10, 820, 100, 50, alm), 43: ("alm", 42, 10, 830, 100, 50, alm),                 # it runs itself for the build
            44: ("ninja", 43, 80, 840, 100, 50, "ninja"),
            50: ("alm", 1, 1, 900, 10, 5, z.join(("alm", "-pv", "app-editors/vim"))), 51: ("alm", 1, 1, 901, 10, 5, z.join(("alm", "--search", "vim"))),
            52: ("alm", 1, 1, 902, 10, 5, z.join(("alm", "why", "app-editors/vim"))), 53: ("alm", 1, 1, 903, 10, 5, "alm"), 54: ("alm", 1, 1, 904, 10, 5, z.join(("alm", "-C", "x/y"))),
            60: ("conmon", 1, 1, 950, 10, 5, z.join((*conmon, "k8s-file:%s"))),
            61: ("emerge", 60, 1, 960, 10, 5, z.join(("/usr/bin/python3.14", "-b", "/usr/lib/python-exec/python3.14/emerge", "-uDN", "@world")))})
        log = Path(d) / "ctr.log"
        log.write_text("2026-12-25T19:24:01+01:00 stdout F >>> Emerging (1 of 9)\n2026-12-25T19:24:02+01:00 stderr F  two words\n2026-12-25T19:24:03+01:00 stdout F " + "ż" * 300 + "\n")
        Path(d, "60/cmdline").write_text(z.join((*conmon, f"k8s-file:{log}")) + z)
        os.symlink("/var/tmp/portage/llvm-core/clang-23.1.8-r1/work/build", f"{d}/44/cwd")
        os.symlink("/", f"{d}/42/cwd")
        tools = Path(tempfile.mkdtemp())
        (tools / "journalctl").write_text(f'#!/bin/sh\ncase "$*" in *CONTAINER_ID_FULL={cid}) printf "[1/9] one\\r\\n\\n[2/9] two\\n";; *) exit 1;; esac\n')
        (tools / "journalctl").chmod(0o755)
        env = {"ZORIA_PROC": d, "PATH": f"{tools}:/usr/bin"}
        out = jhelper("jobs", "42", env=env)
        self.assertEqual([(j["pid"], j["name"], j["project"], j["cwd"]) for j in out["jobs"]], [(42, "alm", "llvm-core/clang-23.1.8-r1", ""), (61, "emerge", "@world", "")])
        self.assertEqual(out["jobs"][0]["ticks"], 100)                                                      # with everything under it
        self.assertEqual((out["hasTail"], out["tail"]), (True, "[1/9] one\n[2/9] two"))
        self.assertEqual(jhelper("jobs", "61", env=env)["tail"], ">>> Emerging (1 of 9)\n two words\n" + "ż" * 120 + "…")
        os.unlink(f"{d}/44/cwd")
        self.assertEqual(jhelper("jobs", env=env)["jobs"][0]["project"], "llvm-core/clang")                 # between two packages: what was asked for


class Idle(unittest.TestCase):
    def command(self, settings, battery=None):
        home = tempfile.mkdtemp()
        os.makedirs(f"{home}/zoria")
        Path(f"{home}/zoria/labwc.json").write_text(json.dumps(settings))
        power = tempfile.mkdtemp()
        if battery:
            os.makedirs(f"{power}/BAT0")
            status, *cap = battery.split()
            Path(f"{power}/BAT0/status").write_text(status + "\n")
            if cap:
                Path(f"{power}/BAT0/capacity").write_text(cap[0] + "\n")
        return jhelper("idle", "--print", power, env={"ZORIA_BASE_CONFIG_HOME": home})

    def test_sleep_waits_for_an_app_and_comes_after_it(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / "bin").mkdir(), (d / "power/BAT0").mkdir(parents=True), (d / "run").mkdir()
            for name, does in (("busctl", f"cat {d}/locks"), ("systemctl", f'echo "$@" >> {d}/did'), ("swayidle", "exec sleep 60")):
                (d / "bin" / name).write_text(f"#!/bin/sh\n{does}\n")
                (d / "bin" / name).chmod(0o755)

            def locks(*held):
                (d / "locks").write_text(json.dumps({"type": "a(ssssuu)", "data": [[[what, "Fox", "copying", mode, 1000, 1] for what, mode in held]]}))
            did = lambda: (d / "did").read_text().split("\n")[:-1] if (d / "did").exists() else []
            env = {"PATH": f"{d}/bin:/usr/bin", "XDG_RUNTIME_DIR": str(d / "run"), "ZORIA_POWER_DIR": str(d / "power"), "ZORIA_BASE_CONFIG_HOME": str(d)}
            due = d / "run/zoria-sleep-due"
            go = lambda *a: subprocess.run([str(ROOT / "bin/zoria-helper"), "idle", *a], env=env, check=True, timeout=20)
            locks(("sleep", "delay"), ("handle-lid-switch", "block"), ("idle", "delay"))        # none of these holds it off
            go("due")
            self.assertEqual((did(), due.exists()), (["suspend"], False))
            locks(("sleep:idle", "block"))
            go("due")
            self.assertEqual((did(), due.exists()), (["suspend"], True))                        # held: noted
            go("awake")
            self.assertFalse(due.exists())                                                      # touched meanwhile: forgotten
            (d / "power/BAT0/status").write_text("Discharging\n"), (d / "power/BAT0/capacity").write_text("4\n")
            go("due")
            self.assertEqual((did(), due.exists()), (["suspend"] * 2, False))                   # nearly empty: not held off
            (d / "power/BAT0/capacity").write_text("80\n")
            watch = subprocess.Popen([str(ROOT / "bin/zoria-helper"), "idle"], env=env)
            try:
                time.sleep(0.5)
                go("due")
                time.sleep(2.6)
                self.assertEqual((did(), due.exists()), (["suspend"] * 2, True))                # still held
                locks()
                time.sleep(2.6)
                self.assertEqual((did(), due.exists()), (["suspend"] * 3, False))               # let go: once
                time.sleep(2.2)
                self.assertEqual(len(did()), 3)
            finally:
                watch.terminate()
                watch.wait(10)

    def test_the_policy_as_swayidle_takes_it(self):
        lock = "sh " + str(ROOT / "scripts/labwc-lock.sh")
        power = "sh " + str(ROOT / "scripts/screen-power.sh")
        due, awake = (str(ROOT / "bin/zoria-helper") + " idle " + w for w in ("due", "awake"))
        self.assertEqual(self.command({}), ["swayidle", "-w", "lock", lock, "timeout", "600", lock, "before-sleep", lock,
                                            "timeout", "900", power + " off", "resume", power + " on"])     # AC: no suspend
        cmd = self.command({"autoLock": False, "lockOnResume": False, "batterySuspend": 0, "screenOff": 0}, "Discharging 50")
        self.assertEqual(cmd, ["swayidle", "-w", "lock", lock])
        self.assertEqual(self.command({}, "Discharging 50")[-5:], ["timeout", "900", due, "resume", awake])   # on battery
        self.assertEqual(self.command({}, "Discharging 5")[-5:], ["timeout", "300", due, "resume", awake])    # below 10 %
        self.assertEqual(self.command({}, "Discharging")[-5:], ["timeout", "900", due, "resume", awake])     # no capacity
        self.assertEqual(self.command({"lockTimeout": 3, "acSuspend": 600})[4:7], ["timeout", "180", lock])

    def test_bad_settings_keep_the_running_policy(self):
        home = tempfile.mkdtemp()
        os.makedirs(f"{home}/zoria")
        for bad in ('{"lockTimeout": 0}', '{"autoLock": "yes"}', '{"screenOff": 1.5}', "{not json"):
            Path(f"{home}/zoria/labwc.json").write_text(bad)
            self.assertNotEqual(helper("idle", "--print", env={"ZORIA_BASE_CONFIG_HOME": home}, ok=False).returncode, 0, bad)
        for script in ("scripts/session.sh", "scripts/labwc-session.sh"):
            self.assertIn('start "$root/bin/zoria-helper" idle', read(script))
            self.assertNotIn("labwc-idle.py", read(script))



class SessionCommon(unittest.TestCase):
    """The keyring, SSH agent, portal files and published environment both supervisors share (scripts/session-common.sh);
    tests/portals_session.py runs them against the real portal in private labwc and Wayfire sessions."""
    CORE = ["WAYLAND_DISPLAY", "DISPLAY", "XDG_CURRENT_DESKTOP", "XDG_SESSION_TYPE", "SSH_AUTH_SOCK", "GNOME_KEYRING_CONTROL",
            "XCURSOR_THEME", "XCURSOR_SIZE"]

    def sh(self, script, env):
        return subprocess.run(["sh", "-c", '. "$1/scripts/session-common.sh"; ' + script, "sh", str(ROOT)], env=env,
                              capture_output=True, text=True, timeout=20)

    def test_two_quick_deaths_ask_for_safe_mode_and_a_long_run_forgets_them(self):
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, XDG_RUNTIME_DIR=tmp, ZORIA_QUICK_EXIT="12")
            quick = "zoria_shell_started; zoria_shell_ended; echo $ZORIA_SAFE"
            long = "zoria_shell_started; _rv_started=$((_rv_started - 60)); zoria_shell_ended; echo $ZORIA_SAFE"
            self.assertEqual([self.sh(s, env).stdout.strip() for s in (quick, quick, quick, long, quick)], ["0", "1", "1", "0", "0"])
            self.assertEqual(Path(tmp, "zoria-quick-exits").read_text().strip(), "1")
        for name in ("scripts/session.sh", "scripts/labwc-session.sh"):
            text = read(name)
            self.assertLess(text.index("zoria_shell_started"), text.index("zoria_shell_ended"), name)

    def test_the_shell_runs_as_qs_zoria(self):
        """In process lists and in fastfetch the shell is "Qs (ZORIA)": it starts from a link of that name to qs. A stub
        qs (sleep) here, never the real shell."""
        with tempfile.TemporaryDirectory() as d:
            stubs = Path(d, "bin")
            stubs.mkdir()
            (stubs / "qs").symlink_to(shutil.which("sleep"))
            env = dict(os.environ, PATH=f"{stubs}:{os.environ['PATH']}", XDG_RUNTIME_DIR=d)
            r = self.sh('b=$(zoria_qs_bin); "$b" 5 & p=$!; sleep 0.3; cat /proc/$p/comm; kill $p; echo "$b"', env)
            comm, path = r.stdout.splitlines()
            self.assertEqual(comm, "Qs (ZORIA)")
            self.assertEqual(Path(path), Path(d, "zoria-shell", "Qs (ZORIA)"))
            self.assertEqual(os.readlink(path), str(stubs / "qs"))
            self.assertEqual(self.sh("zoria_qs_bin", dict(env, XDG_RUNTIME_DIR="")).stdout.strip(), "qs")   # no link: plain qs
        for name in ("scripts/session.sh", "scripts/labwc-session.sh"):
            text = read(name)
            self.assertIn("qs_bin=$(zoria_qs_bin)", text, name)
            self.assertNotRegex(text, r"\bqs -p ", name)
            self.assertIn('"$qs_bin" -p "$root"', text, name)

    def test_both_supervisors_use_it_the_same_way(self):
        for name in ("scripts/session.sh", "scripts/labwc-session.sh"):
            text = read(name)
            self.assertIn('. "$root/scripts/session-common.sh"', text, name)
            for call in ("zoria_keyring", "zoria_ssh_agent", "zoria_portals", "zoria_publish"):
                self.assertIn(call, text, name)
            self.assertNotIn("dbus-update-activation-environment", text, name)      # only through zoria_publish
            self.assertNotIn("gnome-keyring-daemon", text, name)
            published = text[text.index("zoria_publish "):].split("\n\n")[0]
            published = published[:published.index("\n", published.index("\\\n") + 2)]
            for v in self.CORE:
                self.assertIn(v, published.split(), name)
            for v in ("XDG_CONFIG_HOME", "QT_QPA_PLATFORMTHEME", "XDG_STATE_HOME"):   # appearance stays session-local
                self.assertNotIn(v, published, name)
            self.assertLess(text.index("zoria_publish "), text.index("--no-block start"), f"{name}: published before its target starts")
        for name in ("scripts/session.sh", "scripts/labwc-session.sh", "scripts/session-common.sh"):
            self.assertEqual(subprocess.run(["sh", "-n", str(ROOT / name)]).returncode, 0, name)

    def test_inside_a_test_it_never_touches_the_user_wide_systemd(self):
        with tempfile.TemporaryDirectory() as d:
            stubs = Path(d, "bin")
            stubs.mkdir()
            for tool in ("systemctl", "dbus-update-activation-environment"):
                (stubs / tool).write_text(f'#!/bin/sh\necho {tool} "$@" >> "{d}/touched"\n')
                (stubs / tool).chmod(0o755)
            env = {"PATH": f"{stubs}:{os.environ['PATH']}", "ZORIA_TEST": "1", "ZORIA_BASE_CONFIG_HOME": d, "XDG_RUNTIME_DIR": d,
                   "WAYLAND_DISPLAY": "wayland-9"}
            r = self.sh("zoria_ssh_agent; zoria_publish WAYLAND_DISPLAY; echo $?", env)
            self.assertEqual(r.stdout.strip(), "1")
            self.assertIn("refusing", r.stderr)
            self.assertFalse(Path(d, "touched").exists())
            env.pop("ZORIA_TEST")                     # outside a test (only stubs here): the names set, then the restarts
            self.sh("zoria_publish WAYLAND_DISPLAY NOT_SET_ANYWHERE", env)
            lines = Path(d, "touched").read_text().splitlines()
            self.assertEqual(lines[0], "dbus-update-activation-environment --systemd WAYLAND_DISPLAY")
            self.assertIn("try-restart xdg-desktop-portal-gtk.service xdg-desktop-portal-wlr.service xdg-desktop-portal-zoria.service", lines[1])
            self.assertIn("try-restart xdg-desktop-portal.service", lines[2])

    def test_portal_files_per_desktop(self):
        old = ("[preferred]\ndefault=gtk\norg.freedesktop.impl.portal.ScreenCast={0}\norg.freedesktop.impl.portal.Screenshot={0}\n"
               "org.freedesktop.impl.portal.Secret=gnome-keyring\n")
        mark = "# ZORIA's portals: rewritten at each login while this line is here (take it out to keep your own)\n"
        want = mark + old
        none = {"ZORIA_PORTAL_FILE": "/nonexistent/zoria.portal"}
        hyprland = "hyprland" if Path("/usr/share/xdg-desktop-portal/portals/hyprland.portal").exists() else "wlr"
        for desktop, files, cast in (("labwc", ["labwc"], "wlr"), ("wayfire", ["wayfire", "wlroots"], "wlr"), ("hyprland", ["hyprland"], hyprland)):
            with tempfile.TemporaryDirectory() as d:
                Path(d, "xdg-desktop-portal").mkdir()
                Path(d, "xdg-desktop-portal/portals.conf").write_text("[preferred]\ndefault=kde\n")
                self.sh(f"zoria_portals {desktop}", {"PATH": os.environ["PATH"], "ZORIA_BASE_CONFIG_HOME": d, **none})
                got = sorted(f.name for f in Path(d, "xdg-desktop-portal").iterdir())
                self.assertEqual(got, sorted([f"{n}-portals.conf" for n in files] + ["portals.conf"]), desktop)
                for n in files:
                    self.assertEqual(Path(d, f"xdg-desktop-portal/{n}-portals.conf").read_text(), want.format(cast), desktop)
                self.assertEqual(Path(d, "xdg-desktop-portal/portals.conf").read_text(), "[preferred]\ndefault=kde\n")
                Path(d, f"xdg-desktop-portal/{files[0]}-portals.conf").write_text("mine\n")
                self.sh(f"zoria_portals {desktop}", {"PATH": os.environ["PATH"], "ZORIA_BASE_CONFIG_HOME": d, **none})
                self.assertEqual(Path(d, f"xdg-desktop-portal/{files[0]}-portals.conf").read_text(), "mine\n")
                # ZORIA's portal installed: its own files gain it, as do the earlier ZORIAs' (the stopgap line or not); yours stay
                # an older one, that cannot ask for a screen: sharing stays with wlr alone
                own = {"PATH": os.environ["PATH"], "ZORIA_BASE_CONFIG_HOME": d, "ZORIA_PORTAL_FILE": f"{d}/zoria.portal"}
                Path(d, "zoria.portal").write_text("[portal]\nInterfaces=org.freedesktop.impl.portal.Settings;org.freedesktop.impl.portal.FileChooser;\n")
                Path(d, f"xdg-desktop-portal/{files[0]}-portals.conf").unlink()
                self.sh(f"zoria_portals {desktop}", own)
                self.assertIn(f"portal.ScreenCast={cast}\n", Path(d, f"xdg-desktop-portal/{files[0]}-portals.conf").read_text())
                self.assertFalse(Path(d, "xdg-desktop-portal-wlr").exists())
                Path(d, f"xdg-desktop-portal/{files[0]}-portals.conf").write_text("mine\n")
                Path(d, "zoria.portal").write_text((ROOT / "integrations/portal/zoria.portal").read_text())
                if len(files) > 1:
                    Path(d, f"xdg-desktop-portal/{files[1]}-portals.conf").write_text(
                        old.format(cast).replace("default=gtk\n", "default=gtk\norg.freedesktop.impl.portal.FileChooser=index\n"))
                self.sh(f"zoria_portals {desktop}", {"PATH": os.environ["PATH"], "ZORIA_BASE_CONFIG_HOME": d, "ZORIA_PORTAL_FILE": f"{d}/zoria.portal"})
                self.assertEqual(Path(d, f"xdg-desktop-portal/{files[0]}-portals.conf").read_text(), "mine\n")
                Path(d, f"xdg-desktop-portal/{files[0]}-portals.conf").write_text(old.format(cast))
                self.sh(f"zoria_portals {desktop}", {"PATH": os.environ["PATH"], "ZORIA_BASE_CONFIG_HOME": d, "ZORIA_PORTAL_FILE": f"{d}/zoria.portal"})
                for n in files:
                    got = Path(d, f"xdg-desktop-portal/{n}-portals.conf").read_text()
                    self.assertTrue(got.startswith(mark), (desktop, n))
                    self.assertIn("org.freedesktop.impl.portal.Settings=zoria;gtk\norg.freedesktop.impl.portal.FileChooser=zoria;gtk\norg.freedesktop.impl.portal.AppChooser=zoria;gtk\norg.freedesktop.impl.portal.Access=zoria;gtk\norg.freedesktop.impl.portal.Account=zoria;gtk\n", got)
                    self.assertNotIn("=index", got)
                    self.assertIn(f"org.freedesktop.impl.portal.ScreenCast={'zoria;wlr' if cast == 'wlr' else cast}\n", got)
                # which screen is asked by ZORIA's window; a settings file of your own is neither replaced nor hidden
                ask = Path(d, "xdg-desktop-portal-wlr")
                if cast != "wlr":
                    self.assertFalse(ask.exists())
                    continue
                spelled = [*files, "Wayfire"] if desktop == "wayfire" else files
                self.assertEqual(sorted(f.name for f in ask.iterdir()), sorted(spelled))
                self.assertIn("chooser_cmd=/usr/lib/zoria/zoria-portal screen\n", (ask / desktop).read_text())
                run = lambda: self.sh(f"zoria_portals {desktop}", {"PATH": os.environ["PATH"], "ZORIA_BASE_CONFIG_HOME": d, "ZORIA_PORTAL_FILE": f"{d}/zoria.portal"})
                self.sh(f"zoria_portals {desktop}", {"PATH": os.environ["PATH"], "ZORIA_BASE_CONFIG_HOME": d, **none})     # the package gone: so is its question
                self.assertEqual(list(ask.iterdir()), [])
                (ask / desktop).write_text("[screencast]\nmax_fps=30\n")
                run()
                self.assertEqual((ask / desktop).read_text(), "[screencast]\nmax_fps=30\n")
                for f in ask.iterdir():
                    f.unlink()
                (ask / "config").write_text("mine\n")
                run()
                self.assertEqual([f.name for f in ask.iterdir()], ["config"])
        self.assertIn(old.format("wlr").replace("\n", "\\n"), read("tools/helper/labwc.cpp"))   # the labwc install writes what a login updates

class Agenda(unittest.TestCase):
    """The calendar reader (tools/helper/agenda.cpp) on a calendar written for today: zones, repeats, exceptions."""
    def test_repeats_zones_and_exceptions(self):
        import datetime as dt
        import calendar as cal
        from zoneinfo import ZoneInfo
        t = dt.date.today()

        def d(x):
            return x.strftime("%Y%m%d")
        evs = [
            "X-WR-CALNAME:Home",
            f"BEGIN:VEVENT\nUID:3\nSUMMARY:Stand-up\nDTSTART;TZID=America/New_York:{d(t)}T090000\nDTEND;TZID=America/New_York:{d(t)}T091500\nEND:VEVENT",
            f"BEGIN:VEVENT\nUID:4\nSUMMARY:Rent\nDTSTART;VALUE=DATE:{d(t.replace(day=1))}\nRRULE:FREQ=MONTHLY;BYMONTHDAY=-1;COUNT=2\nEND:VEVENT",
            f"BEGIN:VEVENT\nUID:11\nSUMMARY:Last weekday\nDTSTART:{d(t.replace(day=1))}T080000\nRRULE:FREQ=MONTHLY;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1;COUNT=1\nEND:VEVENT",
            f"BEGIN:VEVENT\nUID:9\nSUMMARY:Series\nDTSTART:{d(t)}T120000Z\nDTEND:{d(t)}T130000Z\nRRULE:FREQ=DAILY;COUNT=4\nEXDATE:{d(t + dt.timedelta(days=1))}T120000Z\nEND:VEVENT",
            f"BEGIN:VEVENT\nUID:9\nRECURRENCE-ID:{d(t + dt.timedelta(days=2))}T120000Z\nSUMMARY:Moved\nDTSTART:{d(t + dt.timedelta(days=2))}T150000Z\nDTEND:{d(t + dt.timedelta(days=2))}T160000Z\nEND:VEVENT",
            f"BEGIN:VEVENT\nUID:10\nSUMMARY:Folded long\n  title\nLOCATION:Room 4\\, floor 2\nDTSTART:{d(t)}T160000\nDTEND:{d(t)}T170000\nEND:VEVENT",
            f"BEGIN:VEVENT\nUID:12\nSUMMARY:Trip\nDTSTART;VALUE=DATE:{d(t + dt.timedelta(days=3))}\nDTEND;VALUE=DATE:{d(t + dt.timedelta(days=6))}\nEND:VEVENT",
        ]
        tmp = Path(tempfile.mkdtemp())
        (tmp / "home.ics").write_text("BEGIN:VCALENDAR\r\nVERSION:2.0\r\n" + "\r\n".join(e.replace("\n", "\r\n") for e in evs) + "\r\nEND:VCALENDAR\r\n")
        out = jhelper("agenda", "--from", (t - dt.timedelta(days=1)).isoformat(), "--days", 70, tmp / "home.ics")
        by = {}
        for e in out["events"]:
            by.setdefault(e["title"], []).append(e)
        local = lambda s: dt.datetime.fromisoformat(s)
        ny = dt.datetime(t.year, t.month, t.day, 9, 0, tzinfo=ZoneInfo("America/New_York"))
        self.assertEqual(local(by["Stand-up"][0]["start"]), ny)                       # another zone, the same moment
        last = cal.monthrange(t.year, t.month)[1]
        self.assertEqual(by["Rent"][0]["start"][:10], t.replace(day=last).isoformat())      # the last day of the month
        self.assertTrue(by["Rent"][0]["allDay"])
        lw = max(day for day in range(1, last + 1) if dt.date(t.year, t.month, day).weekday() < 5)
        self.assertEqual(by["Last weekday"][0]["start"][:10], dt.date(t.year, t.month, lw).isoformat())
        series = sorted(local(e["start"]).astimezone(dt.timezone.utc).date() for e in by["Series"])
        self.assertEqual(series, [t, t + dt.timedelta(days=3)])                         # one left out, one moved
        self.assertEqual(local(by["Moved"][0]["start"]).astimezone(dt.timezone.utc).hour, 15)
        self.assertEqual(by["Folded long title"][0]["location"], "Room 4, floor 2")      # unfolded, unescaped
        trip = by["Trip"][0]
        self.assertEqual((trip["start"][:10], trip["end"][:10]), ((t + dt.timedelta(days=3)).isoformat(), (t + dt.timedelta(days=6)).isoformat()))
        self.assertEqual(jhelper("agenda", "/nonexistent")["events"], [])

    def test_a_date_that_is_no_date_is_left_out(self):
        tmp = Path(tempfile.mkdtemp())
        (tmp / "bad.ics").write_text("BEGIN:VCALENDAR\r\nVERSION:2.0\r\n" + "".join(
            f"BEGIN:VEVENT\r\nUID:{n}\r\nSUMMARY:{n}\r\nDTSTART;VALUE=DATE:{day}\r\nRRULE:FREQ=MONTHLY;COUNT=3\r\nEND:VEVENT\r\n"
            for n, day in (("month 99", "20269901"), ("month 0", "20260015"), ("day 0", "20261200"), ("good", "20261223"))) + "END:VCALENDAR\r\n")
        out = jhelper("agenda", "--from", "2026-12-20", "--days", 10, tmp / "bad.ics")["events"]
        self.assertEqual([e["title"] for e in out], ["good"])

    def test_repeats_of_other_calendars(self):
        """checked against python-dateutil on 3600 random rules (2026-12-22); these three kinds were wrong"""
        rules = {
            "FREQ=WEEKLY;INTERVAL=2;BYDAY=FR,SU;WKST=SU": ("20260217T230000", ["2026-12-20", "2026-12-25", "2027-01-03", "2027-01-08", "2027-01-17"]),   # a week that begins on Sunday
            "FREQ=WEEKLY;INTERVAL=2;BYDAY=FR,SU;WKST=MO": ("20260217T230000", ["2026-12-25", "2026-12-27", "2027-01-08", "2027-01-10"]),
            "FREQ=YEARLY;BYDAY=-1TU": ("20240317T090000", ["2026-12-29"]),                                    # the last Tuesday of the year, not of March
            "FREQ=YEARLY;BYDAY=20MO": ("20240317T090000", []),
            "FREQ=YEARLY;BYMONTHDAY=6": ("20250128T180000", ["2027-01-06"]),                                  # the 6th of every month
            "FREQ=YEARLY": ("20201231T233000", ["2026-12-31"]),
            "FREQ=YEARLY;BYMONTH=1,12;BYDAY=MO,TU,WE,TH,FR;BYSETPOS=-1": ("20200101T080000", ["2026-12-31"]),   # one place in the whole year
        }
        tmp = Path(tempfile.mkdtemp())
        evs = [f"BEGIN:VEVENT\r\nUID:{i}\r\nSUMMARY:{i}\r\nDTSTART:{s}\r\nDURATION:PT15M\r\nRRULE:{r}\r\nEND:VEVENT" for i, (r, (s, _)) in enumerate(rules.items())]
        (tmp / "a.ics").write_text("BEGIN:VCALENDAR\r\n" + "\r\n".join(evs) + "\r\nEND:VCALENDAR\r\n")
        out = jhelper("agenda", "--from", "2026-12-20", "--days", 31, tmp / "a.ics")["events"]
        for i, (r, (_, want)) in enumerate(rules.items()):
            self.assertEqual([e["start"][:10] for e in out if e["title"] == str(i)], want, r)


class Watchers(unittest.TestCase):
    """A watcher whose shell loaded anew ends by itself, though the session has SIGPIPE ignored and nothing happens
    that it would print (29 of them had gathered in one evening, 2026-12-23)."""

    def test_nobody_reads_it_any_more(self):
        with tempfile.TemporaryDirectory(prefix="zoria-watch-") as d:
            path = str(Path(d) / "wayfire.sock")
            server = socket.socket(socket.AF_UNIX)
            server.bind(path)
            server.listen(8)
            held = []

            def answer(c):
                try:
                    while True:
                        head = c.recv(4, socket.MSG_WAITALL)
                        if len(head) < 4:
                            return
                        c.recv(int.from_bytes(head, "little"), socket.MSG_WAITALL)
                        c.sendall((2).to_bytes(4, "little") + b"[]")
                except OSError:
                    pass

            def serve():
                while True:
                    try:
                        c = server.accept()[0]
                    except OSError:
                        return
                    held.append(c)
                    threading.Thread(target=answer, args=(c,), daemon=True).start()

            threading.Thread(target=serve, daemon=True).start()
            env = {**os.environ, "WAYFIRE_SOCKET": path, "DBUS_SESSION_BUS_ADDRESS": f"unix:path={d}/none"}
            watchers = {}
            try:
                for name in (("wf", "state-watch"), ("wf", "front-watch"), ("wf", "watch", "view-mapped"), ("bus-watch",)):
                    watchers[name] = subprocess.Popen(["sh", "-c", "trap '' PIPE; exec \"$@\"", "sh", str(HELPER), *name], env=env,
                                                      stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
                time.sleep(1)
                for name, p in watchers.items():
                    self.assertIsNone(p.poll(), f"{name} waits while it is read")
                    p.stdout.close()
                for name, p in watchers.items():
                    try:
                        p.wait(3)
                    except subprocess.TimeoutExpired:
                        self.fail(f"{name} stayed behind")
            finally:
                for p in watchers.values():
                    if p.poll() is None:
                        p.kill()
                    p.wait()
                server.close()
                for c in held:
                    c.close()


class Wiring(unittest.TestCase):
    def test_no_python_sits_in_a_session(self):
        for qml in ("services/KWin.qml", "services/WayfireWindows.qml", "modules/osd/WindowSwitcher.qml", "services/Scan.qml"):
            text = read(qml)
            self.assertNotIn("wayfire-ipc.py", text, qml)
            self.assertNotIn('"python3"', text, qml)
        self.assertIn('[Quickshell.shellPath("bin/zoria-helper"), "wf", "state-watch"]', read("services/KWin.qml"))
        self.assertIn("build-helper.sh", read("scripts/start-session.sh"))
        self.assertIn("build-helper.sh", read("scripts/labwc-session.sh"))
        pkg = read("packaging/arch/PKGBUILD")
        self.assertIn('sh scripts/build-helper.sh "$PWD/bin"', pkg)
        self.assertIn('install -Dm755 bin/zoria-helper "$pkgdir/usr/lib/zoria/zoria-helper"', pkg)

    def test_the_scanner_keys_and_loader(self):
        table = json.loads(read("assets/keys.json"))
        self.assertIn(["Meta+I", ["qs", "ui:scanner"]], table["keys"])
        self.assertIn(["Meta+Alt+I", ["qs", "ui:winmenu"]], table["keys"])
        self.assertIn(["Middle", ["qs", "ui:winmenu-pointer"], ["qs", "ui:winmenu-release"]], table["buttons"])   # a plain middle click
        sc = read("services/Shortcuts.qml")
        self.assertIn('case "scanner": Ui.toggleScanner(); break', sc)
        self.assertIn('{ id: "ui:winmenu"', sc)
        self.assertIn("PanelLoader { wanted: Scan.wanted; linger: 60000; ScanOverlay {} }", read("shell.qml"))
        self.assertIn("scanner = false; Scan.closeMenu()", read("services/Ui.qml"))
        s = read("services/Scan.qml")
        self.assertIn('readonly property bool wanted: Ui.scanner || menuFor !== "" || pendingFocused', s)
        self.assertIn('running: root.reading && !Debug.off("scan")', s)
        self.assertIn("readonly property bool reading: wanted || ShotPick.active", s)

    def test_the_look_is_a_setting_and_slab_workspace_takes_the_inspector(self):
        self.assertIn('key: "scannerStyle", type: "enum"', read("services/Settings.qml"))
        self.assertIn('property string scannerStyle: "hud"', read("config/Config.qml"))
        self.assertIn('"config.scannerStyle": "inspector"', read("presets/slab-workspace.json"))
        self.assertIn("sourceComponent: root.hud ? wheelComponent : columnComponent", read("modules/scan/ScanOverlay.qml"))

    def test_close_and_kill_never_side_by_side_on_the_wheel(self):
        s = read("services/Scan.qml")
        order = [k for k in ("close", "pin", "top", "kill", "move") if f'key: "{k}"' in s]
        self.assertEqual(order, ["close", "pin", "top", "kill", "move"])    # Close at 0, Kill at 3: opposite
        self.assertIn("readonly property var columnOrder: [0, 5, 1, 2, 4, 3]", s)


class DisplaysNative(unittest.TestCase):
    """Displays backend on Wayfire (wlr-randr) and Hyprland (hyprctl), plus partial restore after unplugging a monitor."""

    def test_wayfire_uses_wlr_randr_and_partial_restore_survives_unplug(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            bin_dir = t / "bin"
            bin_dir.mkdir()
            log = t / "wlr.log"
            state_json = t / "outputs.json"
            state_json.write_text(json.dumps([
                {"name": "eDP-1", "enabled": True, "scale": 1.25, "transform": "normal", "position": {"x": 0, "y": 0},
                 "modes": [{"width": 1920, "height": 1200, "refresh": 60000, "current": True}]},
                {"name": "HDMI-A-1", "enabled": True, "scale": 1.0, "transform": "normal", "position": {"x": 1536, "y": 0},
                 "modes": [{"width": 2560, "height": 1440, "refresh": 60000, "current": True}]},
            ]))
            fake = bin_dir / "wlr-randr"
            fake.write_text(f"#!/bin/sh\nif [ \"$1\" = \"--json\" ]; then cat '{state_json}'; exit 0; fi\necho \"$*\" >> '{log}'\n")
            fake.chmod(0o755)
            env = {"ZORIA_COMPOSITOR": "wayfire", "XDG_STATE_HOME": str(t / "state"), "PATH": f"{bin_dir}:{os.environ['PATH']}"}
            read_out = jhelper("displays", "read", env=env)
            self.assertEqual([o["name"] for o in read_out["outputs"]], ["eDP-1", "HDMI-A-1"])
            # Save layout directly and simulate booting with HDMI-A-1 unplugged
            saved = t / "state/zoria/display-layout.json"
            saved.parent.mkdir(parents=True, exist_ok=True)
            saved.write_text(json.dumps([
                {"name": "eDP-1", "enabled": True, "mode": "1920x1200@60Hz", "scale": 1.5, "x": 0, "y": 0, "rotation": "none"},
                {"name": "HDMI-A-1", "enabled": True, "mode": "2560x1440@60Hz", "scale": 1.0, "x": 1536, "y": 0, "rotation": "none"},
            ]))
            state_json.write_text(json.dumps([
                {"name": "eDP-1", "enabled": True, "scale": 1.0, "transform": "normal", "position": {"x": 0, "y": 0},
                 "modes": [{"width": 1920, "height": 1200, "refresh": 60000, "current": True}]},
            ]))
            helper("displays", "restore-session", env=env)
            self.assertIn("--output eDP-1 --on --mode 1920x1200@60Hz --scale 1.5 --pos 0,0 --transform normal", log.read_text())

    def test_hyprland_reads_monitors_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            bin_dir = t / "bin"
            bin_dir.mkdir()
            mons = json.dumps([{
                "id": 0, "name": "eDP-1", "disabled": False, "width": 2880, "height": 1800, "refreshRate": 120.0,
                "x": 0, "y": 0, "scale": 1.5, "transform": 0,
                "availableModes": ["2880x1800@120.00Hz", "1920x1200@60.00Hz"]
            }])
            fake = bin_dir / "hyprctl"
            fake.write_text(f"#!/bin/sh\nif [ \"$1\" = \"monitors\" ]; then printf '%s\\n' '{mons}'; exit 0; fi\nexit 0\n")
            fake.chmod(0o755)
            env = {"ZORIA_COMPOSITOR": "hyprland", "XDG_STATE_HOME": str(t / "state"), "PATH": f"{bin_dir}:{os.environ['PATH']}"}
            read_out = jhelper("displays", "read", env=env)
            self.assertEqual(len(read_out["outputs"]), 1)
            o = read_out["outputs"][0]
            self.assertEqual((o["name"], o["currentModeId"], o["scale"], o["rotation"]), ("eDP-1", "2880x1800@120.00Hz", 1.5, 1))


if __name__ == "__main__":
    unittest.main()
