#!/usr/bin/env python3
"""Files by their names in the launcher (services/FileFinder.qml), typed and pressed in a private Wayfire session, on a home
folder made for the test: applications, then files, then the web; Enter opens a file in its program (a stand-in for
xdg-open writes down which), shows a program or a script in its folder and never starts it, and "more in INDEX" searches
there. Then the search inside one folder: Tab on a folder, or its path, a space and words; the folder is a label in the
field until Backspace takes it away. The pictures: tests/out/launcher-files-*.png.

    python3 tests/launcher_files.py [LOOK...]        palette, deck, looking-glass, descent, two-pane; all when none is named
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from PIL import Image  # noqa: E402
import privatewl as wl  # noqa: E402
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / "tests/out"
SHOTS.mkdir(exist_ok=True)
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)
    return ok


def until(what, seconds=10):
    end = time.time() + seconds
    while time.time() < end:
        if what():
            return True
        time.sleep(0.05)
    return False


def furnish(home):
    """the files of nobody"""
    ages = {"Documents/trips/atlas-hills.pdf": 1, "Pictures/atlas_2026.png": 3, "Projects/atlas-game/notes.md": 20, "Projects/demo/src/node.js": 0,
            "Documents/node.js-notes.md": 34, "bin/deploy.sh": 5, "Documents/50% #1 ąę.txt": 2, ".hidden/atlas-secret.txt": 0}
    ages.update({f"Archive/{i}/old atlas {i}.txt": 100 + i for i in range(7)})
    for name, days in ages.items():
        p = home / name
        p.parent.mkdir(parents=True, exist_ok=True)
        if p.suffix == ".png":
            im = Image.new("L", (320, 200), 30)
            for i in range(0, 320, 16):
                im.paste(90 + i // 2, (i, 200 - i // 2, i + 8, 200))
            im.save(p)
        else:
            p.write_text("#!/bin/sh\ntouch \"$HOME/ran\"\n" if p.suffix == ".sh" else "x" * 3000)
        if p.suffix == ".sh":
            p.chmod(0o755)
        t = time.time() - days * 86400
        os.utime(p, (t, t))
    t = time.time() - 20 * 86400                       # a folder is as old as the last change in it
    os.utime(home / "Projects/atlas-game", (t, t))


def one(look):
    with tempfile.TemporaryDirectory(prefix="zoria-lfiles-") as work:
        home, opened = Path(work) / "home", Path(work) / "opened"
        furnish(home)
        more = {**fixed_apps(work), "ZORIA_FIND_ROOT": str(home), "HOME": str(home), "ZORIA_TEST_OPENED": str(opened)}
        with session("GHOST", extra={"config.crtEffects": False, "config.launcherStyle": look}, env_extra=more, plugins_extra=("stipc",)) as env:
            def ipc(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def rows():
                return [[k, n.split("  ", 1)[-1] if k in ("file", "more") else n] for k, n in json.loads(ipc("launcher", "rows") or "[]")]

            def press(name, times=1):
                for _ in range(times):
                    wl.wayfire_call(env, "stipc/feed_key", {"key": name, "state": True})
                    wl.wayfire_call(env, "stipc/feed_key", {"key": name, "state": False})
                    time.sleep(0.08)

            def typed(text, tag=""):
                ipc("launcher", "toggle")
                time.sleep(0.8)
                subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "30", text], env=env, check=True)
                time.sleep(0.7)
                if tag:
                    subprocess.run(["grim", str(SHOTS / f"launcher-files-{look}-{tag}.png")], env=env, check=True)
                return rows()

            def type_on(text):
                subprocess.run(["wtype", "-s", "100", "-d", "30", text], env=env, check=True)
                time.sleep(0.7)
                return rows()

            def shot(tag):
                subprocess.run(["grim", str(SHOTS / f"launcher-files-{look}-{tag}.png")], env=env, check=True)

            def state():
                return json.loads(ipc("action", "launcherState") or "{}")

            def opens(path, what):
                press("KEY_ENTER")
                got = until(lambda: opened.exists() and opened.read_text() == f"{home}/{path}\n")
                check(got, f"{look}: {what}" + ("" if got else f": {opened.exists() and opened.read_text()}"))
                opened.unlink(missing_ok=True)

            def inside():
                got = typed("projects")
                row = [i for i, (k, n) in enumerate(got) if [k, n] == ["file", "Projects"]]
                if not check(len(row) == 1, f"{look}: the folder is found: {got}"):
                    return
                press("KEY_DOWN", row[0])
                press("KEY_TAB")
                time.sleep(0.6)
                shot("inside")
                check(state()["folder"] == "~/Projects" and rows() == [["file", "node.js"], ["file", "notes.md"]], f"{look}: Tab looks inside it: its newest files: {state()} {rows()}")
                got = type_on("atl")
                check(got == [["file", "atlas-game"]], f"{look}: words look in it alone, no applications and no web: {got}")
                press("KEY_TAB")
                time.sleep(0.5)
                check(state()["folder"] == "~/Projects/atlas-game" and rows() == [["file", "notes.md"]], f"{look}: Tab goes deeper: {state()} {rows()}")
                type_on("no")
                press("KEY_BACKSPACE", 2)
                check(state()["folder"] == "~/Projects/atlas-game", f"{look}: Backspace takes the words first")
                press("KEY_BACKSPACE")
                time.sleep(0.3)
                check(state()["folder"] == "" and state()["asked"], f"{look}: then the folder")
                got = type_on("~/Do")
                check(got[:2] == [["file", "Documents"], ["path", "open  ~/Do"]], f"{look}: a path being typed offers the folder: {got}")
                shot("path")
                got = type_on("cuments atl")
                shot("words")
                check(state()["folder"] == "~/Documents" and got == [["file", "atlas-hills.pdf"]], f"{look}: its name, a space and a word: {state()} {got}")
                opens("Documents/trips/atlas-hills.pdf", "Enter opens what was found there")
                got = typed("~/Pictures zzz")
                shot("nothing")
                check([k for k, _ in got] == ["everywhere"], f"{look}: nothing there: one row says where else: {got}")
                press("KEY_ENTER")
                time.sleep(0.6)
                got = rows()
                check(state()["folder"] == "" and state()["asked"] and got and "zzz" in got[-1][1], f"{look}: Enter keeps the words and looks everywhere: {state()} {got}")
                ipc("launcher", "toggle")
                time.sleep(0.5)
                got = typed("~/Documents/")
                check(got[0] == ["path", "open  ~/Documents/"] and ["file", "trips"] in got, f"{look}: a path typed to its end is what Enter opens: {got}")
                ipc("launcher", "toggle")
                time.sleep(0.5)

            def running(name):
                out = []
                for p in Path("/proc").glob("[0-9]*"):
                    try:
                        if f"XDG_RUNTIME_DIR={env['XDG_RUNTIME_DIR']}".encode() in (p / "environ").read_bytes().split(b"\0"):
                            cmd = [c.decode(errors="replace") for c in (p / "cmdline").read_bytes().split(b"\0")[:-1]]
                            if cmd and cmd[0].endswith(name):
                                out.append((int(p.name), cmd[1:]))
                    except OSError:
                        pass
                return out

            def end(name):
                for pid, _ in running(name):
                    os.kill(pid, 15)
                until(lambda: not running(name))

            def quiet():
                log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
                bad = [x for x in log.splitlines() if any(n in x for n in ("FileFinder", "auncher", "IdentCard", "CommandCenter", "FolderLabel", "keep.js")) and ("WARN" in x or "ERROR" in x)]
                check(not bad, f"{look}: nothing in the log about it" + ("" if not bad else ": " + bad[0]))

            time.sleep(3)
            inside()
            if look in ("descent", "two-pane"):
                quiet()
                return
            got = typed("atlas", "atlas")
            kinds = [k for k, _ in got]
            check([n for k, n in got if k == "file"] == ["atlas-hills.pdf", "atlas_2026.png", "atlas-game"], f"{look}: three files, the later ones first: {got}")
            check(got[0] == ["app", "Atlas"] and kinds[-1] == "web" and kinds == sorted(kinds, key=lambda k: ["file", "more", "web"].index(k) if k in ("file", "more", "web") else -1), f"{look}: applications, files, the web: {kinds}")
            check(["more", "7 more in INDEX"] in got and not any("secret" in n for _, n in got), f"{look}: the others are counted, a hidden one is not")
            first = next(i for i, k in enumerate(kinds) if k == "file")
            press("KEY_DOWN", first + 1)
            time.sleep(0.7)
            subprocess.run(["grim", str(SHOTS / f"launcher-files-{look}-picture.png")], env=env, check=True)
            press("KEY_ENTER")
            check(until(lambda: opened.exists() and opened.read_text() == f"{home}/Pictures/atlas_2026.png\n"), f"{look}: Enter opens the file in its program: {opened.exists() and opened.read_text()}")
            check(until(lambda: not [a for _, a in running("zoria-helper") if a[:1] == ["find"]]), f"{look}: closed: nothing keeps the names")
            opened.unlink(missing_ok=True)

            if look != "palette":                          # there the mouse selects too: only when it is moved
                typed("atlas")
                for y in range(300, 420, 6):
                    wl.wayfire_call(env, "stipc/move_cursor", {"x": 640 if look == "looking-glass" else 660, "y": y})
                    time.sleep(0.02)
                time.sleep(0.4)
                subprocess.run(["grim", str(SHOTS / f"launcher-files-{look}-mouse.png")], env=env, check=True)
                press("KEY_ESC", 2)
                time.sleep(0.4)
            got = typed("node.js", "node")
            check(got == [["file", "node.js"], ["file", "node.js-notes.md"], ["web", "open  node.js"], ["web", "search the web for  “node.js”"]], f"{look}: a file of that name is before the page: {got}")
            press("KEY_ENTER")
            check(until(lambda: opened.exists() and opened.read_text() == f"{home}/Projects/demo/src/node.js\n"), f"{look}: and Enter opens it")
            opened.unlink(missing_ok=True)

            typed("50% #1")
            press("KEY_ENTER")
            check(until(lambda: opened.exists() and opened.read_text() == f"{home}/Documents/50% #1 ąę.txt\n"), f"{look}: a name with odd letters is opened as it is")
            opened.unlink(missing_ok=True)

            if look == "palette":
                got = typed("deploy", "program")
                press("KEY_ENTER")
                check(got[0] == ["file", "deploy.sh"] and until(lambda: running("zoria-files")) and running("zoria-files")[0][1] == ["--select", f"{home}/bin/deploy.sh"], f"a script is shown in its folder: {running('zoria-files')}")
                time.sleep(1)
                check(not opened.exists() and not (home / "ran").exists(), "and is not started")
                end("zoria-files")
                got = typed("atlas")
                press("KEY_DOWN", [k for k, _ in got].index("more"))
                press("KEY_ENTER")
                check(until(lambda: running("zoria-files")) and running("zoria-files")[0][1] == ["--search", "atlas", str(home)], f"more in INDEX: it searches the home folder: {running('zoria-files')}")
                time.sleep(2)
                subprocess.run(["grim", str(SHOTS / "launcher-files-index.png")], env=env, check=True)
                end("zoria-files")
                for text in ("/atlas", ">atlas", ";atlas", "a"):
                    check(not [r for r in typed(text) if r[0] in ("file", "more")], f"no files for {text!r}")
                    press("KEY_ESC", 2)
                    time.sleep(0.3)
                    if json.loads(ipc("action", "launcherState") or "{}").get("asked"):
                        ipc("launcher", "toggle")
            quiet()


for name in sys.argv[1:] or ("palette", "deck", "looking-glass", "descent", "two-pane"):
    one(name)
print("launcher and files: " + ("all good" if not fails else f"{len(fails)} failed"))
sys.exit(bool(fails))
