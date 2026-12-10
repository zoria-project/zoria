"""What the shell costs while nobody touches it (ROADMAP 36): a private labwc session per look, left alone, the shell's
own CPU time read from /proc over a while, and its wake-ups (context switches) per second. A measurement, not a test
with a threshold yet: it prints a table (software rendering, so the numbers are higher than on a GPU).

    python3 tests/power_idle.py [PRESET[:key=value,...] ...]
    python3 tests/power_idle.py --parts PRESET     one session: the shell whole, then each part switched off in turn
"""
import subprocess
import json
import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402

TICK = os.sysconf("SC_CLK_TCK")


def sample(pid):
    with open(f"/proc/{pid}/stat") as f:
        parts = f.read().rsplit(")", 1)[1].split()
    cpu = int(parts[11]) + int(parts[12])
    switches = 0
    for task in os.listdir(f"/proc/{pid}/task"):
        try:
            with open(f"/proc/{pid}/task/{task}/status") as f:
                for line in f:
                    if line.startswith(("voluntary_ctxt_switches", "nonvoluntary_ctxt_switches")):
                        switches += int(line.split()[1])
        except OSError:
            pass
    return cpu, switches


def measure(spec, settle=30, span=30):
    preset, _, rest = spec.partition(":")
    extra = {}
    for kv in filter(None, rest.split(",")):
        k, v = kv.split("=", 1)
        extra["config." + k] = json.loads(v) if v in ("true", "false") or v.lstrip("-").isdigit() else v
    with session(preset, extra=extra or None) as env:
        pid = int(Path(env["REVISH_TEST_QS_PIDFILE"]).read_text().strip())
        time.sleep(settle)
        c0, s0 = sample(pid)
        time.sleep(span)
        c1, s1 = sample(pid)
    return 100.0 * (c1 - c0) / TICK / span, (s1 - s0) / span


def parts(preset, span=15):
    names = ["bar", "dock", "windows", "crt", "panels", "popups", "cava", "dbus", "sysmon"]
    with session(preset) as env:
        pid = int(Path(env["REVISH_TEST_QS_PIDFILE"]).read_text().strip())
        ipc = lambda *a: subprocess.run(["qs", "-p", str(Path(__file__).resolve().parents[1]), "ipc", "call", *a], env=env, capture_output=True, timeout=20)
        time.sleep(12)
        print(f"{'switched off':40} {'cpu %':>7} {'wake-ups/s':>11}", flush=True)
        for name in [None] + names:
            if name:
                ipc("debug", "off", name)
                time.sleep(2)
            c0, s0 = sample(pid)
            time.sleep(span)
            c1, s1 = sample(pid)
            print(f"{name or '(nothing)':40} {100.0 * (c1 - c0) / TICK / span:7.2f} {(s1 - s0) / span:11.1f}", flush=True)
            if name:
                ipc("debug", "on", name)
                time.sleep(2)
    return 0


def netcheck(preset="GHOST"):
    """the upload alert's own reading: no process, the counts still move"""
    with session(preset) as env:
        ipc = lambda *a: subprocess.run(["qs", "-p", str(Path(__file__).resolve().parents[1]), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout
        time.sleep(6)
        seen = []
        for _ in range(6):
            seen.append(json.loads(ipc("debug", "sysmon") or "{}"))
            time.sleep(2)
        print(seen[-1], "rx moved:", any(s.get("rx", 0) > 0 for s in seen), flush=True)
    return 0


def phases(preset="STANDARD"):
    """for a trace: each part off for 8 s, the times printed (to match against strace -tt)"""
    names = ["bar", "dock", "windows", "crt", "panels", "popups", "cava", "dbus", "sysmon"]
    with session(preset) as env:
        ipc = lambda *a: subprocess.run(["qs", "-p", str(Path(__file__).resolve().parents[1]), "ipc", "call", *a], env=env, capture_output=True, timeout=20)
        time.sleep(25)
        print("idle", time.strftime("%H:%M:%S"), flush=True)
        time.sleep(8)
        for name in names:
            ipc("debug", "off", name)
            time.sleep(1)
            print(name, time.strftime("%H:%M:%S"), flush=True)
            time.sleep(8)
            ipc("debug", "on", name)
            time.sleep(4)
        print("end", time.strftime("%H:%M:%S"), flush=True)
    return 0


def barphases(preset="STANDARD"):
    """for a trace: the bar with one of its modules taken out at a time, the times printed"""
    mods = ["launcher", "workspaces", "media", "tray", "kbd", "net", "bt", "vol", "bat", "control", "clock"]
    with session(preset) as env:
        ipc = lambda *a: subprocess.run(["qs", "-p", str(Path(__file__).resolve().parents[1]), "ipc", "call", *a], env=env, capture_output=True, timeout=20)
        time.sleep(25)
        print("all", time.strftime("%H:%M:%S"), flush=True)
        time.sleep(9)
        for m in mods:
            ipc("action", "setting", "config.barModules", json.dumps([x for x in mods if x != m]))
            time.sleep(3)
            print("-" + m, time.strftime("%H:%M:%S"), flush=True)
            time.sleep(8)
        ipc("action", "setting", "config.barModules", "[]")
        time.sleep(3)
        print("none", time.strftime("%H:%M:%S"), flush=True)
        time.sleep(8)
        print("end", time.strftime("%H:%M:%S"), flush=True)
    return 0


def main():
    if sys.argv[1:2] == ["--bar"]:
        return barphases(sys.argv[2] if len(sys.argv) > 2 else "STANDARD")
    if sys.argv[1:2] == ["--phases"]:
        return phases(sys.argv[2] if len(sys.argv) > 2 else "STANDARD")
    if sys.argv[1:2] == ["--net"]:
        return netcheck(sys.argv[2] if len(sys.argv) > 2 else "GHOST")
    if sys.argv[1:2] == ["--parts"]:
        return parts(sys.argv[2] if len(sys.argv) > 2 else "STANDARD")
    specs = sys.argv[1:] or ["STANDARD", "GHOST", "GHOST:crtEffects=false"]
    print(f"{'look':40} {'cpu %':>7} {'wake-ups/s':>11}", flush=True)
    for spec in specs:
        cpu, wakes = measure(spec)
        print(f"{spec:40} {cpu:7.2f} {wakes:11.1f}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
