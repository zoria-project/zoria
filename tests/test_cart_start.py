#!/usr/bin/env python3
"""CART as the default interface (ROADMAP Open work 7.7): a session that starts in CART, and the pad's guide button.

    python3 tests/test_cart_start.py

A private Wayfire session (tests/wsession.py) whose settings say config.cartAtStart and config.cartPadGuide, as the
installer's "CART first" writes them. The controller is zoria-cart pad's pretend pad ($ZORIA_CART_PAD_STUB: the lines added to a
file are its presses), so no device is made and nothing of yours is read. Checked: CART is up when the session
starts; the guide button leaves it for the desktop; on the desktop the guide button (and only it) opens CART again; a
reload of the shell does not open it a second time; with the setting off the guide button does nothing.
Screenshots: .work/shots/cart-start-*.png

The unit part (tests/run.py's "unit" stage finds it): zoria-cart pad's pretend pad in both modes, without a session.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from urllib.parse import quote

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"
CART = ROOT / "bin/zoria-cart"


def press(path, *words):
    """The pretend pad (zoria-cart pad, ZORIA_CART_PAD_STUB): the lines added to its file are presses."""
    with open(path, "a") as f:
        f.write("\n".join(words) + "\n")
    time.sleep(0.4)                                         # the pad looks every 50 ms


class PadStandIn(unittest.TestCase):
    def words(self, mode, presses):
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "pad-words"
            f.write_text("leave\n")                         # from an earlier run: not a press
            os.utime(f, (time.time() - 60, time.time() - 60))   # the pad reads lines of the last 5 s as presses not yet heard
            p = subprocess.Popen([str(CART), "pad", *mode], env=dict(os.environ, ZORIA_CART_PAD_STUB=str(f)),
                                 stdout=subprocess.PIPE, text=True)
            try:
                time.sleep(0.6)
                press(f, *presses)
            finally:
                p.terminate()
                out, _ = p.communicate(timeout=5)
            return out.split()

    def test_inside_cart_every_press_is_a_word(self):
        out = self.words([], ["up", "accept", "leave", "menu"])
        self.assertEqual(out[-4:], ["up", "accept", "leave", "menu"])
        self.assertEqual(out.count("leave"), 1)

    def test_on_the_desktop_only_the_guide_button_is_heard(self):
        # a long press (guidelong: sleep, in CART), the quick menu, the held state: none of it opens CART
        self.assertEqual(self.words(["--guide"], ["up", "accept", "guidelong", "select", "hold 1", "hold 0", "leave", "menu"]), ["guide"])


def main():
    from wsession import session
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix="zoria-cart-start-"))
    for d in ("Steam", "Pictures", "Videos", "Music"):
        (base / d).mkdir()
    words = base / "pad-words"
    words.write_text("")                                    # the pretend pad is plugged in
    extra = {"ZORIA_CART_STEAM": str(base / "Steam"), "ZORIA_CART_PICTURES": str(base / "Pictures"), "ZORIA_CART_VIDEOS": str(base / "Videos"),
             "ZORIA_CART_MUSIC": str(base / "Music"), "ZORIA_CART_PAD_STUB": str(words)}
    log_copy = SHOTS / "cart-start-session.log"
    with session("STANDARD", extra={"config.cartAtStart": True, "config.cartPadGuide": True}, env_extra=extra) as env:
        try:
            def qs(*args):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *args], env=env, capture_output=True, text=True).stdout.strip()

            def state():
                try:
                    return json.loads(qs("cart", "state") or "{}")
                except ValueError:
                    return {}

            def wait(cond, t=10.0):
                t0 = time.time()
                while time.time() - t0 < t:
                    s = state()
                    if s and cond(s):
                        return s
                    time.sleep(0.3)
                return state()

            def settings_app(*a):
                """this session's Settings application (app.qml, ZORIA_APP=cfg), as tests/test_settings_app.py finds it"""
                for pid in subprocess.run(["pgrep", "-f", "app.qml"], capture_output=True, text=True).stdout.split():
                    try:
                        e = Path(f"/proc/{pid}/environ").read_bytes().split(b"\0")
                    except OSError:
                        continue
                    if b"ZORIA_APP=cfg" in e and ("WAYLAND_DISPLAY=" + env.get("WAYLAND_DISPLAY", "")).encode() in e:
                        return subprocess.run(["qs", "ipc", "--pid", pid, "call", "app", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()
                return ""

            def until(pred, t=15.0):
                t0 = time.time()
                while time.time() - t0 < t:
                    if pred():
                        return True
                    time.sleep(0.3)
                return pred()

            def shot(name):
                subprocess.run(["grim", str(SHOTS / f"cart-start-{name}.png")], env=env)

            s = wait(lambda s: s.get("active"), 15)
            check(s.get("active") is True and s.get("pivot") == "home", f"the session starts in CART, on the home pivot ({s.get('active')}, {s.get('pivot')})")
            check(s.get("guide") is False, "while CART is open the desktop's guide listener is not running")
            time.sleep(1.5)
            shot("open")
            press(words, "leave")
            s = wait(lambda s: s.get("active") is False, 6)
            check(s.get("active") is False, "the guide button inside CART leaves it")
            s = wait(lambda s: s.get("guide") is True, 6)
            check(s.get("guide") is True, "on the desktop the guide button is listened for (config.cartPadGuide)")
            check(json.loads(qs("action", "inspect") or "{}").get("settingsReady") is True, "the ordinary desktop is there")
            time.sleep(1.0)
            shot("desktop")
            press(words, "up", "accept", "menu", "y", "guidelong", "select")
            time.sleep(2.0)
            check(state().get("active") is False, "on the desktop the other buttons are left alone")
            press(words, "leave")
            s = wait(lambda s: s.get("active") is True, 6)
            check(s.get("active") is True, "config.cartPadGuide: the guide button opens CART from the desktop")
            qs("cart", "close")
            wait(lambda s: s.get("active") is False and s.get("guide") is True, 6)
            before = json.loads(qs("action", "inspect") or "{}").get("loadedAt")
            qs("action", "run", "ui:reload")
            t0 = time.time()
            while time.time() - t0 < 30:
                i = qs("action", "inspect")
                if i.startswith("{") and json.loads(i).get("loadedAt") != before and json.loads(i).get("settingsReady"):
                    break
                time.sleep(0.5)
            time.sleep(3.0)
            s = state()
            check(s.get("active") is False, f"a reload of the shell does not open CART again ({s.get('active')})")
            s = wait(lambda s: s.get("guide") is True, 6)
            check(s.get("guide") is True, "after the reload the guide button is listened for again")
            # Settings → System → Session: both switches, set from the Settings application
            qs("panel", "domain", "SESSION")
            check(until(lambda: settings_app("shown") == "SESSION"), f"Settings opens on the Session page ({settings_app('shown')!r})")
            check(settings_app("get", "config.cartPadGuide") == "true" and settings_app("get", "config.cartAtStart") == "true",
                  "the page has both CART switches, on")
            time.sleep(1.5)
            shot("settings")
            settings_app("set", "config.cartPadGuide", quote(json.dumps(False)))
            check(until(lambda: qs("action", "get", "config.cartPadGuide") == "false"), "Settings: the guide button switched off")
            s = wait(lambda s: s.get("guide") is False, 6)
            check(s.get("guide") is False, "with config.cartPadGuide off nothing listens on the desktop")
            press(words, "leave")
            time.sleep(2.0)
            check(state().get("active") is False, "and the guide button does not open CART")
            settings_app("set", "config.cartAtStart", quote(json.dumps(False)))
            check(until(lambda: qs("action", "get", "config.cartAtStart") == "false"), "Settings: CART at the start switched off")
            qs("panel", "close", "cfg")
            time.sleep(1.5)
            saved = {}
            for f in (Path(env["XDG_STATE_HOME"]) / "quickshell/by-shell").glob("*/settings.json"):
                saved = json.loads(f.read_text())
            check(saved.get("config.cartAtStart") is False and saved.get("config.cartPadGuide") is False,
                  f"both are saved in the settings file ({saved.get('config.cartAtStart')}, {saved.get('config.cartPadGuide')})")
        finally:
            try:                                           # the mark of this shell process (services/Cart.qml), not left behind
                pid = Path(env["ZORIA_TEST_QS_PIDFILE"]).read_text().strip()
                (Path(env["XDG_RUNTIME_DIR"]) / f"zoria-cart-started-{pid}").unlink(missing_ok=True)
            except OSError:
                pass
            try:
                log_copy.write_text((Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace"))
            except OSError:
                pass

    log = re.sub(r"\x1b\[[0-9;]*m", "", log_copy.read_text(errors="replace") if log_copy.exists() else "")
    bad = [line for line in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", line) and re.search(r"modules/cart|Cart\.qml|CartScreen|CartTile|CartStyle", line)]
    check(not bad, f"no warnings from CART {bad[:4]}")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
