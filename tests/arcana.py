#!/usr/bin/env python3
"""The tarot look (Config.arcana; VESPER, LANTERN, ASHEN; PRESETS D59) in a private Wayfire session: the aces follow a drag
and a click, the icon mutes; the way out lays five cards, a letter only arms what asks twice and Escape puts it back; the
three presets draw without a warning. Pictures land in .work/shots/arcana-*.png. No sound and no backlight is touched: the
dragged aces belong to a small shell of the test's own, and `systemctl` is a stub.

    python3 tests/arcana.py
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import ipc, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
PINS = ["org.test.Editor", "nemo", "firefox", "org.test.Mail", "org.test.Music", "org.test.Code"]
ACES = """//@ pragma UseQApplication
import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Io
import qs.config
import qs.components
ShellRoot {
    id: root
    property real sound: 0.62
    property real light: 0.7
    property int mutes: 0
    IpcHandler { target: "aces"; function state(): string { return JSON.stringify([root.sound, root.light, root.mutes]) } }
    PanelWindow {
        implicitWidth: 480; implicitHeight: 200
        anchors { left: true; top: true }
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Overlay
        color: "#17181d"
        AceSlider { x: 40; y: 20; width: 400; ace: "sword"; label: "Volume"; glyph: Theme.g(0xF057E); value: root.sound; muted: root.mutes % 2 === 1
                    onMoved: v => root.sound = v; onGlyphClicked: root.mutes++ }
        AceSlider { x: 40; y: 80; width: 400; ace: "wand"; label: "Brightness"; glyph: Theme.g(0xF00E0); value: root.light; onMoved: v => root.light = v }
    }
}
"""


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="zoria-arcana-"))
    apps = fixed_apps(tmp)
    asked = tmp / "systemctl.log"
    stub = tmp / "stub-bin/systemctl"
    stub.write_text(f'#!/bin/sh\necho "$@" >> {asked}\n')
    stub.chmod(0o755)
    apps["PATH"] = f"{tmp / 'stub-bin'}:{wl.TEST_BIN}:{os.environ['PATH']}"
    extra = {"config.dockPins": PINS, "config.avatar": str(ROOT / "assets/brand/zoria-project-512.png")}
    with session("VESPER", extra=extra, env_extra=apps, plugins_extra=("stipc",)) as env:
        def shot(name):
            subprocess.run(["grim", str(SHOTS / f"arcana-{name}.png")], env=env, check=True)

        def press(*keys):
            args = ["wtype", "-k", "Shift_L", "-s", "300"]          # the first key of a wtype call is lost
            for k in keys:
                args += ["-k", k, "-s", "150"]
            subprocess.run(args, env=env, capture_output=True)

        def run(what):
            ipc(env, "run", what)
            time.sleep(1.1)

        time.sleep(4)
        for name in ("VESPER", "LANTERN", "ASHEN"):
            if name != "VESPER":
                ipc(env, "preset", name)
                time.sleep(4)
            low = name.lower()
            check(ipc(env, "get", "config.arcana").strip('"') == "true", f"{name} has its cards")
            subprocess.run(["notify-send", "-a", "HOURGLASS", "Tea is ready", "The four minutes are up"], env=env, capture_output=True)
            time.sleep(1.2)
            run("ui:launcher")
            press("Right")
            shot(low + "-launcher")
            run("ui:launcher")
            run("ui:control")
            shot(low + "-control")
            run("ui:control")
            run("ui:session")
            press("Right", "Right")
            shot(low + "-session")
            press("p")                                              # once: it asks, it does not act
            time.sleep(0.5)
            shot(low + "-session-armed")
            press("Escape")
            time.sleep(0.4)
            press("Escape")
            time.sleep(1)
        check(not asked.exists() or "poweroff" not in asked.read_text(), "one press of P only asks")

        own = tmp / "aces"
        own.mkdir()
        for entry in ROOT.iterdir():
            if entry.name not in ("shell.qml", "app.qml", ".work", ".git"):
                (own / entry.name).symlink_to(entry)
        (own / "shell.qml").write_text(ACES)
        log = tmp / "aces.log"
        proc = subprocess.Popen(["qs", "-p", str(own)], env=env, stdout=open(log, "w"), stderr=subprocess.STDOUT)
        try:
            time.sleep(5)

            def state():
                out = subprocess.run(["qs", "-p", str(own), "ipc", "--pid", str(proc.pid), "call", "aces", "state"], env=env, capture_output=True, text=True).stdout
                try:
                    return json.loads(out)
                except ValueError:
                    return [-1, -1, -1]

            def move(x, y):
                wl.wayfire_call(env, "stipc/move_cursor", {"x": x, "y": y})

            def button(mode, x, y):
                move(x, y)
                time.sleep(0.15)
                wl.wayfire_call(env, "stipc/feed_button", {"mode": mode, "combo": "BTN_LEFT"})
                time.sleep(0.15)

            move(700, 500)
            shot("aces")
            check(state() == [0.62, 0.7, 0], f"the aces stand at their values ({state()})")
            button("press", 250, 42)
            move(210, 42)
            time.sleep(0.1)
            button("release", 180, 42)
            s = state()
            check(0.15 < s[0] < 0.4 and s[1] == 0.7, f"a drag along the blade sets the sound ({s})")
            button("press", 390, 102)
            button("release", 390, 102)
            check(state()[1] > 0.95, f"a click at the wand's end is full light ({state()})")
            button("press", 48, 42)
            button("release", 48, 42)
            check(state()[2] == 1, "the icon mutes")
            shot("aces-muted")
        finally:
            proc.terminate()
            proc.wait(8)
        for where in (log, Path(env["ZORIA_WORK"]) / "qs2.log"):
            bad = [x for x in where.read_text(errors="replace").splitlines()
                   if any(w in x for w in ("rcana", "AceSlider", "SessionScreen", "Greeting.qml", "Workspaces.qml", "Launcher.qml", "NotificationCard.qml", "BarButton.qml"))
                   and ("WARN" in x or "ERROR" in x)]
            check(not bad, f"no warning from the cards in {where.name}" + "".join("\n        " + b[:200] for b in bad[:6]))
    shutil.rmtree(tmp, ignore_errors=True)               # links to the system's folders: the links go, not what they lead to
    print("FAIL: " + "; ".join(fails) if fails else "PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
