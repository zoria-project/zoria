#!/usr/bin/env python3
"""Speaking instead of typing (services/Voice.qml, modules/osd/VoiceStrip.qml) in a private Wayfire session, with a stand-in for
the microphone and for whisper.cpp (tests/bin): no real microphone is opened. The words come into the window that was spoken
to, letter for letter and without an Enter, or into the launcher; never anywhere else. Pictures: .work/shots/voice-*.png.

    python3 tests/voice.py [PRESET [LAUNCHER STYLE]]"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402
sys.path.insert(0, str(ROOT / "tests/shim"))
import wayfire  # noqa: E402
from tokens import tokens  # noqa: E402

PRESET = sys.argv[1] if len(sys.argv) > 1 else "GHOST"
STYLE = sys.argv[2] if len(sys.argv) > 2 else "palette"

try:
    import gi
    gi.require_version("Gtk", "3.0")
except (ImportError, ValueError):
    print("skip: no GTK 3 for Python, the window that is spoken to is made with it")
    sys.exit(0)

SHOTS = ROOT / ".work/shots"
SHOTS.mkdir(parents=True, exist_ok=True)
fails = []
ALL = "Zażółć gęślą jaźń: „tak”, 50% & <b>x</b> $HOME `ls` \\n 'q' \"Q\" ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789 — こんにちは."


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)
    return ok


def until(what, seconds=6):
    end = time.time() + seconds
    while time.time() < end:
        if what():
            return True
        time.sleep(0.05)
    return False


# the key as a user would set it, in the lines the adapter writes for it
KEY = "[command]\n" + "\n".join(x for x in wayfire.render(tokens("terminal"), [{"key": "Meta+M", "action": "voice"}], ROOT)[0].splitlines() if "voice" in x)

with tempfile.TemporaryDirectory(prefix="zoria-voice-") as work:
    d = Path(work)
    home, mic, words, heard = d / "home", d / "mic", d / "words", d / "heard"
    (home / "Documents/trips").mkdir(parents=True)
    (d / "data/whisper").mkdir(parents=True)
    (d / "data/whisper/ggml-large-v3-turbo-q5_0.bin").write_bytes(b"x")
    mic.write_text("voice")
    more = {**fixed_apps(work), "HOME": str(home), "ZORIA_FIND_ROOT": str(home), "XDG_DATA_HOME": str(d / "data"), "MIC": str(mic), "WORDS": str(words), "HEARD": str(heard),
            "ZORIA_TEST_OPENED": str(d / "opened")}
    with session(PRESET, extra={"config.crtEffects": False, "config.launcherStyle": STYLE}, env_extra=more, plugins_extra=("stipc",), ini_extra=KEY) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def state():
            return json.loads(ipc("action", "voiceState") or "{}")

        def phase(p):
            return until(lambda: state().get("phase") == p)

        def run(a):
            ipc("action", "run", a)

        def speak(what="fix the title too.", hold=1.0):
            words.write_text(what)
            run("voice-on")
            time.sleep(hold)
            run("voice-off")

        def shot(name):
            subprocess.run(["grim", str(SHOTS / f"voice-{PRESET.lower().replace(' ', '-')}-{STYLE}-{name}.png")], env=env, check=True)

        def tap(key):
            for down in (True, False):
                wl.wayfire_call(env, "stipc/feed_key", {"key": key, "state": down})

        def key(name, down):
            wl.wayfire_call(env, "stipc/feed_key", {"key": name, "state": down})

        def listened():
            return len(heard.read_text().splitlines()) if heard.exists() else 0

        def window(app, title):
            typed = d / f"typed-{title}"
            p = subprocess.Popen([sys.executable, "-B", str(ROOT / "tests/type_target.py"), app, title], env={**env, "TYPED": str(typed)}, stderr=subprocess.DEVNULL)
            v = lambda: next((v for v in wl.wayfire_call(env, "window-rules/list-views", {}) if v.get("title") == title and v.get("mapped")), None)
            check(until(lambda: v() and v()["activated"], 10), f"the window {title} is there and in front")
            time.sleep(.5)
            return p, (lambda: typed.read_text() if typed.exists() else ""), (lambda: (d / f"typed-{title}.keys").read_text().split() if (d / f"typed-{title}.keys").exists() else []), v

        time.sleep(1)
        chat, said, keys, view = window("chat", "Chat")
        words.write_text(ALL)
        run("voice-on")
        time.sleep(1.4)
        s = state()
        check(s["phase"] == "listening" and s["into"] == "Chat" and s["bars"] > 10, f"held: it listens, for that window: {s}")
        shot("listening")
        check(view()["activated"], "the window keeps the keyboard meanwhile")
        run("voice-off")
        check(until(lambda: said() == ALL), f"let go: the words stand in it, every letter: {said()!r}")
        check(phase("") and not {"Return", "KP_Enter", "Escape"} & set(keys()), "nothing is sent: no Enter, no Esc")

        speak(" And this.", hold=.05)
        check(until(lambda: state()["latched"]), "a short press leaves it listening")
        time.sleep(1)
        shot("latched")
        tap("KEY_ENTER")
        check(until(lambda: said() == ALL + "And this."), f"Enter ends it, and is not typed: {said()[len(ALL):]!r} {keys()}")
        speak("never", hold=.05)
        time.sleep(.7)
        n = listened()
        tap("KEY_ESC")
        check(phase("") and until(lambda: view()["activated"]), "Esc throws it away, and the window has the keyboard back")
        time.sleep(1)
        check(listened() == n and said() == ALL + "And this." and "Escape" not in keys(), "nothing was written down, and the window saw no Esc")

        for first, last in (("KEY_M", "KEY_LEFTMETA"), ("KEY_LEFTMETA", "KEY_M")):      # whichever finger goes up first
            was = said()
            words.write_text(" By key.")
            key("KEY_LEFTMETA", True)
            key("KEY_M", True)
            check(phase("listening"), "the key held: it listens")
            time.sleep(1)
            key(first, False)
            time.sleep(.1)
            key(last, False)
            check(until(lambda: said() == was + "By key."), f"{first} let go first: it is written down: {said()[len(was):]!r}")
        now = said()

        mic.write_text("quiet")
        speak()
        check(phase("trouble") and "silence" in state()["trouble"], f"silence: it says so: {state()['trouble']}")
        shot("silence")
        mic.write_text("voice")

        n = listened()
        safe, inside, _, _ = window("org.keepassxc.KeePassXC", "Passwords")
        speak()
        check(phase("trouble") and "passwords" in state()["trouble"] and listened() == n and inside() == "", "a password manager is not spoken to")
        safe.terminate()
        until(lambda: view()["activated"])
        time.sleep(.3)
        words.write_text("for the chat only")
        run("voice-on")
        time.sleep(.8)
        other, inside, _, _ = window("other", "Other")
        run("voice-off")
        check(phase("trouble") and "clipboard" in state()["trouble"], f"another window came in front: {state()['trouble']}")
        got = subprocess.run(["wl-paste", "-n"], env=env, capture_output=True, text=True, timeout=10).stdout
        check(inside() == "" and "for the chat" not in said() and got == "for the chat only", f"the words are typed into neither, they are in the clipboard: {got!r}")
        other.terminate()
        chat.terminate()
        time.sleep(1)

        asked = lambda: json.loads(ipc("action", "launcherState") or "{}")["asked"]
        rows = lambda: json.loads(ipc("launcher", "rows") or "[]")
        speak("Trips.")
        check(until(asked) and until(lambda: any("trips" in r[1].lower() for r in rows())), f"no window: the launcher opens with the words: {rows()[:2]}")
        check(any("“Trips”" in r[1] for r in rows()), "without the full stop")
        shot("launcher")
        check(not (d / "opened").exists(), "and waits for your Enter")
        speak("again")
        check(until(lambda: any("“Trips again”" in r[1] for r in rows())), f"spoken to when open, it adds to what is there: {rows()[-1:]}")
        speak("no", hold=.05)
        time.sleep(.6)
        tap("KEY_ESC")
        time.sleep(.5)
        check(asked() and state()["phase"] == "", "Esc throws the recording away and leaves the launcher open")
        n = listened()
        ipc("launcher", "toggle")
        time.sleep(.6)
        ipc("launcher", "toggle")
        time.sleep(.6)
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "30", "*"], env=env, check=True)
        time.sleep(.5)
        speak()
        check(phase("trouble") and listened() == n, "LOCKET's passwords in the launcher take no spoken words")
        text = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
        bad = [x for x in text.splitlines() if any(n in x for n in ("Voice", "MicButton", "auncher")) and ("WARN" in x or "ERROR" in x)]
        check(not bad, "nothing in the log about it" + ("" if not bad else ": " + bad[0]))
print("voice: " + ("all good" if not fails else f"{len(fails)} failed"))
sys.exit(bool(fails))
