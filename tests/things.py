#!/usr/bin/env python3
"""One menu for the same thing wherever it is met (ROADMAP 214, services/Things.qml), in a private Wayfire session: a link and
the whole text of a notice, a clipboard entry and a file in the launcher, clicked with a pointer; what each choice does. The
browser, the editor and the file manager are stand-ins that write down how they were called.

    python3 tests/things.py
"""
import json
import subprocess
import sys
import tempfile
import time
from datetime import date, timedelta
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)
    return ok


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    mount = Path(tempfile.mkdtemp(prefix="zoria-things-")) / "fs"        # a desktop filesystem of its own, gone with the shell
    with session("STANDARD", plugins_extra=("stipc",), env_extra={"ZORIA_FS_MOUNT": str(mount)}) as env:
        work = Path(env["ZORIA_NOTES_DIR"]).parent

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def until(want, seconds=6):
            end = time.time() + seconds
            while time.time() < end:
                if want():
                    return True
                time.sleep(0.1)
            return want()

        def click(x, y, button="BTN_LEFT"):
            for method, data in (("move_cursor", {"x": x, "y": y}), ("feed_button", {"combo": button, "mode": "press"}), ("feed_button", {"combo": button, "mode": "release"})):
                subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", "stipc/" + method, json.dumps(data)], env=env, capture_output=True)
                time.sleep(0.15)

        def items():
            return json.loads(ipc("menu", "items") or "[]")

        def labels():
            return [i[0] for i in items() if i]

        def notice(title, body, app="Telegram Desktop"):
            subprocess.run(["notify-send", "-a", app, title, body], env=env)
            time.sleep(0.9)

        def shot(tag):
            time.sleep(0.4)
            subprocess.run(["grim", str(SHOTS / f"things-{tag}.png")], env=env)

        def tasks():
            f = Path(env["XDG_STATE_HOME"]) / "zoria/strata/duties.json"
            return json.loads(f.read_text())["tasks"] if f.exists() else []

        def notes():
            return {p.name: p.read_text() for p in Path(env["ZORIA_NOTES_DIR"]).glob("*.md")}

        def clear():
            ipc("menu", "dismiss")
            ipc("notifs", "clear")
            time.sleep(0.5)

        time.sleep(2)
        # ---- a link in a notice
        notice("Ada", "https://example.org/plan.pdf <b>is</b> & stays")
        click(930, 620)
        check(until(lambda: labels() == ["Open", "Download", "Task: today", "Remind me…", "Copy", "Ask"]), f"a link in a notice: {items()}")
        check(json.loads(ipc("notifs", "popups") or "[]") == ["telegram desktop"], "the click is the link's, not the card's: the notice stays")
        shot("notice")
        ipc("menu", "choose", "Copy")
        check(until(lambda: subprocess.run(["wl-paste", "-n"], env=env, capture_output=True, text=True, timeout=5).stdout == "https://example.org/plan.pdf"), "Copy copies the link")
        click(930, 620)
        until(items)
        ipc("menu", "choose", "Task: today")
        check(until(lambda: [(t["text"], t["day"]) for t in tasks()] == [("Ada: https://example.org/plan.pdf", date.today().isoformat())]), f"a task says who it is from: {tasks()}")
        clear()

        # ---- the whole text: its day and time
        notice("Bo", "Oddać klucze w piątek 14:30")
        click(1224, 574)
        days = (4 - date.today().weekday()) % 7 or (0 if time.strftime("%H:%M") < "14:30" else 7)
        friday = date.today() + timedelta(days)
        check(until(lambda: labels() and labels()[0].startswith("Task: ") and labels()[0].endswith(" 14:30")), f"the text's own menu names its time: {items()}")
        shot("text")
        ipc("menu", "choose", labels()[0] if labels() else "")
        check(until(lambda: any(t["day"] == friday.isoformat() and t["at"] == "14:30" and t["text"].startswith("Bo: Oddać klucze") for t in tasks())), f"the task is on friday at 14:30: {tasks()[-1:]}")
        ipc("menu", "things", "Zadzwonić jutro 9:15\ndrugi wiersz: 'a' \"b\" $HOME `id`")
        until(items)
        before = notes()
        ipc("menu", "choose", "Note")
        check(until(lambda: len(notes()) == len(before) + 1), "a note is a file of its own")
        new = [t for n, t in notes().items() if n not in before]
        check(new and new[0].endswith("\n\nZadzwonić jutro 9:15\ndrugi wiersz: 'a' \"b\" $HOME `id`\n"), f"with the text as it was: {new}")
        ipc("menu", "things", "Zadzwonić jutro 9:15")
        until(items)
        ipc("menu", "choose", "Remind me…")
        check(until(lambda: labels()[:3] == ["Tomorrow 09:15", "In 15 minutes", "In 1 hour"]), f"Remind me… asks when, the text's time first: {labels()}")
        shot("remind")
        ipc("menu", "choose", "Tomorrow 09:15")
        rem = lambda: [json.loads(p.read_text()) for p in work.rglob("reminders.json")]  # noqa: E731
        check(until(lambda: "Zadzwonić jutro 9:15" in json.dumps(rem(), ensure_ascii=False)), "the reminder is kept")
        clear()

        # ---- the clipboard's history: the whole entry, not the row's beginning
        long = "początek " + "słowo " * 60 + "koniec"
        subprocess.run(["wl-copy"], input=long, text=True, env=env, timeout=5)
        time.sleep(1.2)
        ipc("clipboard", "toggle")
        time.sleep(1.2)
        shot("clipboard-rows")
        subprocess.run(["wtype", "-M", "shift", "-k", "F10", "-m", "shift"], env=env, timeout=5)
        check(until(lambda: "Note" in labels()), f"Shift+F10 on a clipboard entry: {labels()}")
        shot("clipboard")
        before = notes()
        ipc("menu", "choose", "Note")
        check(until(lambda: any(long in t for n, t in notes().items() if n not in before)), "the note has all of it")
        clear()

        # ---- a file, and a place in one
        paper = work / "paper.txt"
        paper.write_text("one\ntwo\n")
        ipc("menu", "things", f"{paper}:2")
        check(until(lambda: labels()[:1] == ["Open at line 2"]) and "Lock or sign…" in labels() and "Show in folder" in labels() and labels()[-1] == "Rename by content", f"a file and a line: {items()}")
        shot("file")
        ipc("menu", "choose", "Lock or sign…")
        check(until(lambda: "Lock with LOCKET" in labels()), f"LOCKET's own entries are one step in: {labels()}")
        ipc("menu", "dismiss")
        ipc("menu", "things", f"{paper}:2")
        until(items)
        ipc("menu", "choose", "Open at line 2")
        args = lambda: subprocess.run(["pgrep", "-af", str(paper)], capture_output=True, text=True).stdout  # noqa: E731
        check(until(lambda: "zoria-weles" in args() and f"{paper}:2" in args(), 12), f"WELES is given the line: {args()!r}")
        time.sleep(2.5)
        shot("weles")
        subprocess.run(["pkill", "-f", f"zoria-weles.*{work.name}"])

        # ---- what was chosen here is nobody else's to read
        log = (mount / "styx.log").read_text() if (mount / "styx.log").exists() else ""
        check(mount.is_mount() and "klucze" not in log and "początek" not in log, "private text is not in styx.log")

        # ---- the new verbs from a script, and NOX switched off
        subprocess.run([str(ROOT / "bin/zoriafs"), "styx", "--mount", str(mount), "--verb", "task", "from a script tomorrow 8:00"], env=env, timeout=10)
        tomorrow = (date.today() + timedelta(1)).isoformat()
        check(until(lambda: any(t["day"] == tomorrow and t["at"] == "08:00" for t in tasks())), "zoria styx --verb task")
        ipc("action", "setting", "config.noxInFiles", "false")
        time.sleep(0.5)
        ipc("menu", "things", "some words")
        check(until(items) and "NOX" not in json.dumps(items()) and labels()[-1] == "Copy", f"NOX is not offered when it is switched off: {labels()}")
        ipc("menu", "dismiss")

        log = [x for x in (work / "qs2.log").read_text(errors="replace").splitlines() if any(f in x for f in ("Things", "when.js", "NotificationCard", "ContextMenu", "Launcher.qml", "Notes.qml", "Clipboard.qml")) and any(k in x for k in ("rror", "WARN", "loop"))]
        check(not log, "no QML warning" + "".join("\n      " + x for x in log[:6]))
    print("PASS" if not fails else f"FAIL ({len(fails)})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
