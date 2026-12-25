"""What ZORIA offers NOX (services/DesktopMd.qml), in a private session with the real shell: new colours out of a few and
one step back, looks by name, a timer, and what may be read without asking. No model, no NOX: its door alone (IPC "nox").
The sound and SIPHON are only asked what they would do.

    python3 tests/nox_tools.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path
from urllib.parse import quote

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    with session("GHOST") as env:
        def nox(fn, *a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "nox", fn, *(quote(x, safe="") for x in a)], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        page = nox("desktop")
        block = page.split("```zoria\n")[1].split("\n```")[0].splitlines()
        by = {line.split("  #")[0]: line for line in block}
        check("- preset GHOST" in page, "the page says which look is on")
        for want, inside in (("theme:NAME", "GRUVBOX"), ("preset:NAME", "HALCYON"), ("tell:PART", "one of: system, sound"), ("timer:TIME NAME", ""), ("download:URL", ""), ("volume:N", "")):
            check(want in by and inside in by[want], f"{want} is offered")
        check("theme:undo" not in by, "nothing to take back yet")
        print(f"      the page is {len(page)} characters, about {len(page) // 3.6:.0f} tokens")

        new = "palette:Violet Hour bg=#120a1c fg=#40304f accent=#b388ff"
        look = json.loads(nox("look", new))
        check(look["name"] == "VIOLET HOUR" and len(look["colors"]) == 12 and look["moved"] == ["text"], f"the card gets the whole palette and what was moved ({look['moved']})")
        check(nox("label", new) == "dress the desktop in new colours: VIOLET HOUR", "and says it in words")
        check("colours of the preset" in nox("desktop"), "asking changed nothing")
        check(nox("act", new) != "", "worn")
        time.sleep(1.5)
        page = nox("desktop")
        check("colours VIOLET HOUR" in page and "VIOLET HOUR" in page.split("theme:NAME")[1].split("\n")[0] and "theme:undo" in page, "it is on, kept among the colours, and can be taken back")
        again = json.loads(nox("look", new))
        check(again["name"] == "VIOLET HOUR 2", "the same name once more writes over nothing")
        theme = next(Path(env["XDG_STATE_HOME"]).rglob("app-theme.json"), None)
        check(theme and json.loads(theme.read_text())["bg"] == "#120a1c", "the programs take it too")
        check("put the colours back" in nox("act", "theme:undo"), "taken back")
        time.sleep(1.5)
        check("colours of the preset" in nox("desktop") and theme and json.loads(theme.read_text())["bg"] != "#120a1c", "the preset's own colours are back")
        check(nox("act", "theme:gruvbox") == "dress the desktop in the colours of GRUVBOX", "colours by their name")

        check(nox("act", "timer:25m tea") == "start a timer: 25m, tea", "a timer starts")
        time.sleep(0.5)
        check(nox("tell", "timers").startswith("tea: ") and "left" in nox("tell", "timers"), f"and can be read ({nox('tell', 'timers')})")
        nox("act", "timer:stop tea")
        time.sleep(0.5)
        check(nox("tell", "timers") == "(no timers)", "and ends by its name")
        check("memory" in nox("tell", "system"), "the system is told")
        check(nox("label", "download:https://example.org/a.iso") == "download with SIPHON: https://example.org/a.iso", "a download says its whole address")
        for no in ("palette:X bg=red fg=#fff accent=#fff", "theme:NOTHING", "preset:NOTHING", "timer:soon", "volume:900", "download:file:///etc/passwd", "media:format", "cmd:true", "ui:session"):
            check(nox("allows", no) == "false" and nox("act", no) == "", f"refused: {no}")
        check(nox("tell", "locket") == "" and nox("tell", "passwords") == "", "no secret is told")

        check(nox("act", "preset:PORCELAIN") == "change the whole look to PORCELAIN", "a whole look by its name")
        t0 = time.time()
        while time.time() - t0 < 25 and "- preset PORCELAIN" not in nox("desktop"):
            time.sleep(0.5)
        page = nox("desktop")
        check("- preset PORCELAIN" in page and "preset:undo" in page, f"it is on after the shell started again ({time.time() - t0:.1f} s), and can be taken back")
        log = (Path(env["ZORIA_WORK"]) / "qs.log")
        text = log.read_text() if log.exists() else ""
        bad = [ln for ln in text.splitlines() if ("DesktopMd" in ln or "Themes.qml" in ln or "palette.js" in ln) and "WARN" in ln]
        check(not bad, f"no warning from it ({bad[:3]})")
    print("nox tools: all good" if not fails else f"nox tools: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
