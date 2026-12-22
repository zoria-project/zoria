"""How long Settings takes to open: from the shell's order to its window on the screen, on one page after another
(services/Panels.qml, app.qml, modules/panels/SettingsPanel.qml). In a private Wayfire session.

    python3 tests/settings_start.py [ROUNDS] [PAGE...] [--pages] [--preset=NAME]     (--pages: a picture of every page)
"""
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from privatewl import wayfire_call  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

LIMIT = 1.5        # seconds, the quickest of the rounds: what else the machine does is not the window's fault


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 5
    pages = [a for a in sys.argv[2:] if not a.startswith("--")] or ["BEHAVIOUR", "PRESETS", "MY CHANGES"]
    bad = 0
    preset = next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--preset=")), "GHOST")
    with session(preset) as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def there():
            return [v for v in wayfire_call(env, "window-rules/list-views") or []
                    if v.get("type") == "toplevel" and v.get("mapped", True) and v.get("title", "").strip("\u200b") == "Settings"]

        def until(want, secs=20):
            t0 = time.time()
            while time.time() - t0 < secs:
                if bool(there()) == want:
                    return True
                time.sleep(0.01)
            return False

        for _ in range(60):
            if call("lock", "state"):
                break
            time.sleep(0.3)
        time.sleep(3)
        for page in pages:
            took = []
            for _ in range(rounds):
                t0 = time.time()
                call("panel", "domain", page)
                if not until(True):
                    print("no window; there are:", [v.get("title") for v in wayfire_call(env, "window-rules/list-views") or []])
                    return 1
                took.append(time.time() - t0)
                time.sleep(0.5)
                call("panel", "close", "cfg")
                until(False)
                time.sleep(0.4)
            best = min(took)
            ok = best <= LIMIT
            bad += not ok
            print(("ok    " if ok else "FAIL  ") + f"{page}: {best:.2f} s ({', '.join(f'{t:.2f}' for t in took)})", flush=True)
        # closed and opened again at once: the one on its way out is followed by a new one
        call("panel", "domain", "BEHAVIOUR")
        until(True)
        time.sleep(0.5)
        call("panel", "close", "cfg")
        call("panel", "open", "cfg")
        time.sleep(3)
        again = bool(there())
        bad += not again
        print(("ok    " if again else "FAIL  ") + "opened again right after closing, it is there", flush=True)
        if "--pages" in sys.argv:
            import json
            shots = ROOT / ".work/shots" / ("settings" if preset == "GHOST" else "settings-" + preset.lower())
            shots.mkdir(parents=True, exist_ok=True)
            source = (ROOT / "modules/settings/settingsPages.js").read_text()
            names = [n for part in re.findall(r"groups: \[(.*?)\]", source, re.S) for n in json.loads("[" + part.strip().rstrip(",") + "]")]
            for n in names:
                call("panel", "domain", n)
                time.sleep(0.9)
                subprocess.run(["grim", str(shots / (n.replace(" ", "-") + ".png"))], env=env)
            print(f"      {len(names)} pages in {shots}")
    log = (ROOT / ".work/shots/wsession.log").read_text(errors="replace")
    warns = [l for l in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", l) and re.search(r"Settings|settings/", l) and "SystemSettings.qml" not in l]
    print(("FAIL  " if warns else "ok    ") + "no warnings from the settings" + "".join("\n      " + w[:200] for w in warns[:6]))
    return 1 if bad or warns else 0


if __name__ == "__main__":
    sys.exit(main())
