"""NOX asked for a new colour theme, from the words to the desktop that wears it, in a private session with the real shell
and the real window: the card shows a little window in the new colours, ANOTHER ONE asks the model again, WEAR IT puts it
on, and one click takes it back. The model is a stand-in.

    python3 tests/nox_dress.py [PRESET]
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from nox_mock_server import MockLlama  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    preset = sys.argv[1] if len(sys.argv) > 1 else "GHOST"
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "nox"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    new = lambda name, bg, fg, accent: {"tool": "new_theme", "args": {"name": name, "background": bg, "foreground": fg, "accent": accent}}
    server = MockLlama([new("Nightshade", "#120a1c", "#40304f", "#b388ff"), new("Plum Smoke", "#1a0d18", "#f3e3ee", "#e88fc7"), {"content": "Plum Smoke is on."},
                        {"tool": "theme", "args": {"name": "gruvbox"}}, {"content": "left"}]).start()
    extra = {"config.noxServer": server.url, "config.noxWorkspace": tempfile.mkdtemp(prefix="zoria-nox-dress-"), "config.noxMode": "desktop"}
    try:
        with session(preset, extra=extra, env_extra={"ZORIA_NOX_ONLY_SERVER": "1"}, plugins_extra=("stipc",)) as env:
            def nox(*a):
                return subprocess.run([str(ROOT / "bin/zoria-nox"), *a], env=env, capture_output=True, text=True, timeout=30).stdout

            def state():
                return json.loads(nox("--state") or "{}")

            def wait(cond, seconds=20):
                t0 = time.time()
                while time.time() - t0 < seconds:
                    s = state()
                    if s and cond(s):
                        return s
                    time.sleep(0.2)
                return state()

            def bg():
                f = next(Path(env["XDG_STATE_HOME"]).rglob("app-theme.json"), None)
                return json.loads(f.read_text())["bg"] if f else ""

            def click(name):
                view = lambda: next(v for v in wl.wayfire_call(env, "window-rules/list-views") if v.get("app-id") == "zoria-nox")
                wl.wayfire_call(env, "window-rules/focus-view", {"id": view()["id"]})
                time.sleep(0.6)
                box = json.loads(nox("--state"))["buttons"][name]
                b = view().get("base-geometry", view()["geometry"])
                wl.wayfire_call(env, "stipc/move_cursor", {"x": b["x"] + (b["width"] - box["window"][0]) // 2 + box["x"], "y": b["y"] + (b["height"] - box["window"][1]) + box["y"]})
                time.sleep(0.2)
                wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})

            def shot(name):
                time.sleep(0.6)
                subprocess.run(["grim", str(SHOTS / f"nox-dress-{name}-{preset.lower().replace(' ', '-')}.png")], env=env, check=True)

            t0 = time.time()
            def worn():
                f = next(Path(env["XDG_STATE_HOME"]).rglob("app-theme.json"), None)
                return json.loads(f.read_text())["preset"] if f else ""
            while time.time() - t0 < 10 and worn() != preset:                          # the session starts in STANDARD's colours and puts this preset on a moment later
                time.sleep(0.2)
            before = bg()
            check(before, f"the colours before are known ({before})")
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "nox", "ask", "I would like a new colour theme that is dark violet"], env=env, capture_output=True, timeout=30)        # as the launcher's "?" does
            s = wait(lambda s: "WEAR IT" in s.get("buttons", {}))
            check(s["approvals"] and s["approvals"][0]["text"] == "dress the desktop in new colours: NIGHTSHADE" and {"DENY", "ANOTHER ONE", "WEAR IT"} <= set(s["buttons"]) and "ALWAYS HERE" not in s["buttons"],
                  f"the card offers the new colours ({s['approvals']}, {sorted(s.get('buttons', {}))})")
            shot("card")
            check(bg() == before, f"nothing has changed yet ({bg()})")
            click("ANOTHER ONE")
            s = wait(lambda s: s["approvals"] and "PLUM" in s["approvals"][0]["text"] and "WEAR IT" in s.get("buttons", {}))
            check(s["approvals"] and "PLUM SMOKE" in s["approvals"][0]["text"] and "another one" in str(server.requests[-1]["messages"][-1]["content"]), "ANOTHER ONE: the model is told and thinks of another")
            click("WEAR IT")
            s = wait(lambda s: not s["busy"] and "BACK TO THE COLOURS BEFORE" in s.get("buttons", {}))
            check(bg() == "#1a0d18" and "BACK TO THE COLOURS BEFORE" in s["buttons"], f"WEAR IT: the desktop wears it ({bg()})")
            check("colours PLUM SMOKE" in str(server.requests[-1]["messages"][-1]["content"]), "and NOX reads that it does")
            shot("worn")
            click("BACK TO THE COLOURS BEFORE")
            t0 = time.time()
            while time.time() - t0 < 8 and bg() != before:
                time.sleep(0.2)
            s = wait(lambda s: "BACK TO THE COLOURS BEFORE" not in s.get("buttons", {}))
            check(bg() == before and "BACK TO THE COLOURS BEFORE" not in s["buttons"], "one click, and the colours are as before")
            nox("--ask", "gruvbox", "please")
            s = wait(lambda s: "WEAR IT" in s.get("buttons", {}))
            check(s["approvals"] and "GRUVBOX" in s["approvals"][0]["text"] and "ANOTHER ONE" not in s["buttons"], "colours by their name are shown the same way")
            click("DENY")
            wait(lambda s: not s["busy"])
            check(bg() == before, "DENY: nothing changed")
    finally:
        server.stop()
    print("nox dress: all good" if not fails else f"nox dress: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
