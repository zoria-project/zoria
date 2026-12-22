#!/usr/bin/env python3
"""Settings → Permissions in a private Wayfire, with a permission store of the test's own (never yours): what is kept is
listed, a click on Remove takes that one back and leaves the others.

    python3 tests/permissions_page.py [PRESET]
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

HELPER = str(ROOT / "bin/zoria-helper")
STORE = ["org.freedesktop.impl.portal.PermissionStore", "/org/freedesktop/impl/portal/PermissionStore", "org.freedesktop.impl.portal.PermissionStore"]
KEPT = [("screenshot", "screenshot", "org.example.Painter", "yes"), ("devices", "camera", "org.example.Caller", "yes"),
        ("devices", "camera", "org.example.Painter", "no"), ("location", "location", "org.example.Maps", "EXACT"), ("documents", "x", "org.example.Hidden", "yes")]


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    shots = ROOT / ".work/shots"
    shots.mkdir(parents=True, exist_ok=True)
    with session(sys.argv[1] if len(sys.argv) > 1 else "STANDARD", extra={"config.crtEffects": False}, plugins_extra=("stipc",)) as env:
        data = Path(env["ZORIA_WORK"]) / "store"
        data.mkdir()
        store = subprocess.Popen(["/usr/lib/xdg-permission-store"], env={**env, "XDG_DATA_HOME": str(data)})
        try:
            time.sleep(1)
            for table, id_, app, answer in KEPT:
                subprocess.run(["busctl", "--user", "call", *STORE, "SetPermission", "sbssas", table, "true", id_, app, "1", answer], env=env, check=True)
            check((data / "flatpak/db/screenshot").exists(), "the store is the test's own")

            def kept():
                return sorted((c["id"], c["app"], c["allowed"]) for c in json.loads(subprocess.run([HELPER, "consents", "list"], env=env, capture_output=True, text=True).stdout))
            check(kept() == [("camera", "org.example.Caller", True), ("camera", "org.example.Painter", False), ("location", "org.example.Maps", True),
                             ("screenshot", "org.example.Painter", True)], f"yes and no both, and nothing the page has no name for ({kept()})")
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "panel", "domain", "PERMISSIONS"], env=env, capture_output=True)
            time.sleep(7)
            subprocess.run(["grim", str(shots / "permissions-page.png")], env=env, check=True)

            def wf(method, d):
                subprocess.run([HELPER, "wf", method, json.dumps(d)], env=env, capture_output=True)
            if len(sys.argv) < 2:                                     # STANDARD at 1280 by 720: Remove of the first row
                wf("stipc/move_cursor", {"x": 1033, "y": 183})
                time.sleep(0.4)
                for mode in ("press", "release"):
                    wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
                    time.sleep(0.1)
                time.sleep(2)
                check(len(kept()) == 3 and ("camera", "org.example.Caller", True) not in kept(), f"Remove takes the first back, the others stay ({kept()})")
                subprocess.run(["grim", str(shots / "permissions-page-after.png")], env=env, check=True)
        finally:
            store.terminate()
    print("\n" + (f"{len(fails)} failed" if fails else "all good"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
