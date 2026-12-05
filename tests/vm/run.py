#!/usr/bin/env python3
"""The ReviSH greeter under real greetd and PAM, in a throwaway VM: boot, the greeter on screen, a wrong password, the right
one, and the session it starts (labwc with the ReviSH shell). Headless QEMU/KVM, driven and photographed over QMP.

    sh tests/vm/make.sh          # once: the package, then the VM's disk in .work/vm (tests/vm/build-image.sh)
    python3 tests/vm/run.py

The disk is used read-only (-snapshot), so every run starts from the same freshly installed system. The VM's only
account is `tester` / `test-pass`, with the VM's own PAM: nothing here authenticates against this machine.
Pictures: .work/shots/vm-<n>.png; the VM's serial console: .work/vm/serial.log.
"""
import json
import os
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VM = ROOT / ".work/vm"
SHOTS = ROOT / ".work/shots"

KEYS = {" ": "spc", "-": "minus", ".": "dot", "/": "slash", "_": ("shift", "minus"), ":": ("shift", "semicolon")}


class Qmp:
    def __init__(self, path):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.connect(str(path))
        self.f = self.s.makefile("rw")
        self.read()
        self.cmd("qmp_capabilities")

    def read(self):
        while True:
            msg = json.loads(self.f.readline())
            if "event" not in msg:
                return msg

    def cmd(self, name, **args):
        self.f.write(json.dumps({"execute": name, "arguments": args}) + "\n")
        self.f.flush()
        return self.read()

    def shot(self, path):
        return self.cmd("screendump", filename=str(path), format="png")

    def key(self, *names):
        self.cmd("send-key", keys=[{"type": "qcode", "data": n} for n in names])
        time.sleep(0.08)

    def type(self, text):
        for ch in text:
            k = KEYS.get(ch, ch)
            if isinstance(k, tuple):
                self.key(*k)
            elif ch.isupper():
                self.key("shift", ch.lower())
            else:
                self.key(k)


def busy(png):
    """How much of the picture is not one flat colour: 0 for a black or empty screen."""
    from PIL import Image, ImageStat
    im = Image.open(png).convert("L").resize((320, 180))
    return ImageStat.Stat(im).stddev[0]


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what, flush=True)
        if not ok:
            fails.append(what)

    for need in ("disk.img", "vmlinuz", "initramfs.img"):
        if not (VM / need).exists():
            sys.exit(f"{VM / need} is missing: run sh tests/vm/make.sh first")
    SHOTS.mkdir(parents=True, exist_ok=True)
    qmp_path = VM / "qmp.sock"
    qmp_path.unlink(missing_ok=True)
    serial = VM / "serial.log"
    # the disk stays as built: the VM writes to an overlay, read afterwards for the logs it left
    overlay = VM / "run.qcow2"
    overlay.unlink(missing_ok=True)
    subprocess.run(["qemu-img", "create", "-q", "-f", "qcow2", "-F", "raw", "-b", str(VM / "disk.img"), str(overlay)], check=True)
    qemu = subprocess.Popen([
        "qemu-system-x86_64", "-enable-kvm", "-cpu", "host", "-m", "2560", "-smp", "2",
        "-kernel", str(VM / "vmlinuz"), "-initrd", str(VM / "initramfs.img"),
        "-append", "root=/dev/vda rw console=ttyS0 loglevel=3 systemd.show_status=0 systemd.journald.forward_to_console=1",
        "-drive", f"file={overlay},format=qcow2,if=virtio",
        "-device", "virtio-vga", "-display", "none", "-serial", f"file:{serial}",
        "-qmp", f"unix:{qmp_path},server=on,wait=off", "-nic", "none"],
        stdout=open(VM / "qemu.log", "w"), stderr=subprocess.STDOUT)
    try:
        t0 = time.time()
        while not qmp_path.exists() and time.time() - t0 < 20:
            time.sleep(0.2)
        q = Qmp(qmp_path)
        # the greeter: greetd starts labwc with the ReviSH greeter on the first VT
        shot = SHOTS / "vm-1.png"
        t0, up = time.time(), False
        while time.time() - t0 < 150 and not up:
            time.sleep(3)
            q.shot(shot)
            up = shot.exists() and busy(shot) > 8
        time.sleep(6)
        q.shot(shot)
        check(up, f"the VM boots into the ReviSH greeter ({round(time.time() - t0)} s) — {shot.name}")
        log = serial.read_text(errors="replace")
        check(" login:" in log, "the serial console is up as well (systemd booted)")
        # a wrong password: greetd says no through PAM, the greeter stays
        q.key("end")
        q.type("wrong-pass")
        q.key("ret")
        time.sleep(4)
        q.shot(SHOTS / "vm-2.png")
        check(busy(SHOTS / "vm-2.png") > 8, "a wrong password leaves the greeter up, with its message — vm-2.png")
        # the right one: the session the greeter has first (labwc; the ReviSH Hyprland / Wayfire entries are left out
        # because those compositors are not installed in the VM, TryExec)
        q.type("test-pass")
        q.key("ret")
        shot = SHOTS / "vm-3.png"
        t0, session = time.time(), False
        while time.time() - t0 < 90 and not session:
            time.sleep(4)
            q.shot(shot)
            session = busy(shot) > 8 and time.time() - t0 > 12
        time.sleep(10)
        q.shot(shot)
        check(session, f"the right password starts the session — {shot.name}")
        q.key("esc")                        # the welcome, if it is up
        time.sleep(3)
        q.shot(SHOTS / "vm-4.png")
        check(busy(SHOTS / "vm-4.png") > 3, "the desktop after the welcome — vm-4.png")
    finally:
        try:                                   # a clean shutdown, so what the VM wrote reaches its disk
            q.cmd("system_powerdown")
            qemu.wait(60)
        except Exception:
            qemu.terminate()
            try:
                qemu.wait(15)
            except subprocess.TimeoutExpired:
                qemu.kill()
    after = VM / "after.img"
    subprocess.run(["qemu-img", "convert", "-O", "raw", str(overlay), str(after)], check=True)
    for path in ("/home/tester/.local/state/revish/session.log",):
        out = subprocess.run(["debugfs", "-R", f"cat {path}", str(after)], capture_output=True, text=True, errors="replace")
        if out.stdout.strip():
            (SHOTS / ("vm-" + Path(path).name)).write_text(out.stdout)
        started = "starting labwc" in out.stdout and "Configuration Loaded" in out.stdout
        check(started, "the session the greeter started is labwc with the ReviSH shell (its session.log: .work/shots/vm-session.log)")
    journal = serial.read_text(errors="replace")
    check("pam_authenticate: AUTH_ERR" in journal and "session opened for user tester" in journal,
          "greetd asked PAM: the wrong password was refused, the right one opened a session")
    after.unlink(missing_ok=True)
    overlay.unlink(missing_ok=True)
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
