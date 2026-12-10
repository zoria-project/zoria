#!/usr/bin/env python3
"""What a right click on an application offers (ROADMAP 70), in a private labwc session, through the shell's IPC (the
test sessions have no pointer): pin, a desktop shortcut, a picture of your own for it and the default back. The shortcut
and the picture are yours: they are kept through a change of preset.

    python3 tests/app_actions.py
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
APP = "revish-test-app"


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    data = Path(tempfile.mkdtemp(prefix="revish-apps-"))
    (data / "applications").mkdir()
    (data / "applications" / f"{APP}.desktop").write_text("[Desktop Entry]\nType=Application\nName=Test Application\nExec=true\nIcon=utilities-terminal\n")
    picture = data / "mine.png"
    subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=magenta:s=96x96", "-frames:v", "1", "-y", str(picture)], check=True)
    with session("STANDARD", env_extra={"XDG_DATA_HOME": str(data)}) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def js(*a):
            for _ in range(20):
                try:
                    return json.loads(ipc(*a))
                except ValueError:
                    time.sleep(0.5)
            return None

        time.sleep(6)
        menu = js("appMenu", APP)
        check(menu == ["Open", "Pin", "Add Desktop Shortcut", "-", "Change Icon…"], f"an application's menu ({menu})")
        default = ipc("iconOf", APP)
        check(default != "" and "mine.png" not in default, f"its own icon to start with ({default})")

        ipc("pin", APP)
        ipc("deskShortcut", APP, "true")
        ipc("ownIcon", APP, str(picture))
        time.sleep(1.5)
        menu = js("appMenu", APP)
        check(menu == ["Open", "Unpin", "Remove Desktop Shortcut", "-", "Change Icon…", "Restore Default Icon"], f"pinned, on the desktop, with your picture ({menu})")
        check(ipc("iconOf", APP) == "file://" + str(picture), f"your picture is its icon ({ipc('iconOf', APP)})")
        check(js("get", "config.desktopShortcuts") == [APP], "it is on the desktop")
        subprocess.run(["grim", str(SHOTS / "app-actions-desktop.png")], env=env)

        ipc("preset", "VESPER")
        for _ in range(30):
            time.sleep(0.5)
            if ipc("get", "config.presetName").strip('"') == "VESPER":
                break
        time.sleep(3)
        check(js("get", "config.desktopShortcuts") == [APP], "another preset: the shortcut is still on the desktop")
        check(ipc("iconOf", APP) == "file://" + str(picture), "and your picture is still its icon")
        check(js("get", "config.dockPins") is not None and APP in js("get", "config.dockPins"), "and it is still pinned")

        ipc("ownIcon", APP, "")
        ipc("deskShortcut", APP, "false")
        time.sleep(1.5)
        check(ipc("iconOf", APP) == default, "the default icon comes back")
        check(js("get", "config.desktopShortcuts") == [], "and the shortcut is gone when removed")

    print("app actions: all good" if not fails else f"app actions: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
