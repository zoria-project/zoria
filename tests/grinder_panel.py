#!/usr/bin/env python3
"""The GRINDER panel in a private labwc session (tests/lsession.py): it opens from PANELS, reads a song, and the edits
its grid, mixer and song strip make (the same functions, called over the `grinder` IPC target) land on the right lines
of the right section; playing streams to /dev/null ($GRINDER_PLAYER) and follows a switch from song to section.

    python3 tests/grinder_panel.py [PRESET]       a screenshot goes to .work/shots/grinder-panel.png
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SONG = """bpm 200
bars 2
inst kick  kick
inst hat   hat
inst snare snare
pat kick  x...x...x...x...
pat hat   euclid(5,16)
pat snare ....x.......x...

section intro
mute kick

section drop
pat snare 2 xxxxxxxxxxxxxxxx

song intro drop
"""


def main():
    preset = sys.argv[1] if len(sys.argv) > 1 else "standard"
    failures = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            failures.append(what)

    with session(preset, env_extra={"GRINDER_PLAYER": "cat > /dev/null"}) as env:
        work = Path(env["REVISH_WORK"])
        (work / "grinder").mkdir(exist_ok=True)
        script = work / "grinder/song.gr"
        script.write_text(SONG)

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *map(str, a)], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def state():
            try:
                return json.loads(ipc("grinder", "state"))
            except ValueError:
                return {}

        def settle(pred=lambda s: True, tries=60):
            for _ in range(tries):
                s = state()
                if s and not s.get("stale") and not s.get("waiting") and pred(s):
                    return s
                time.sleep(0.4)
            return state()

        def lines():
            return script.read_text().splitlines()

        ipc("panel", "open", "beat")
        s = settle(lambda s: s.get("sections"))
        check(s.get("file", "").endswith("song.gr"), "the panel opens the script in the GRINDER folder")
        check(s.get("sections") == ["main", "intro", "drop"] and s.get("order") == ["intro", "drop"], "it reads the sections and the song")
        time.sleep(1.5)
        keep = ROOT / ".work/shots"
        keep.mkdir(parents=True, exist_ok=True)
        subprocess.run(["grim", str(keep / "grinder-panel.png")], env=env)

        # the groundwork: a click edits its base line in place
        ipc("grinder", "cell", 0, "kick", 0, 2, "false")
        settle()
        check("pat kick  x.x.x...x...x..." in lines(), "a click in main edits main's pattern line")
        # a section: a click on an inherited row writes a line of its own into that section, nowhere else
        ipc("grinder", "cell", 1, "hat", 1, 0, "false")
        settle()
        body = lines()
        intro = body.index("section intro")
        drop = body.index("section drop")
        own = [i for i, l in enumerate(body) if l.startswith("pat hat ") and i != body.index("pat hat   euclid(5,16)")]
        check(len(own) == 1 and intro < own[0] < drop and body[own[0]].startswith("pat hat ") and body[own[0]].split()[2][0] == ".",
              "a click on an inherited row in a section copies it into that section")
        check("pat hat   euclid(5,16)" in body, "the groundwork's euclid line stays as it was")
        # two clicks in a row both land (the second waits for the engine's view of the first)
        ipc("grinder", "cell", 2, "snare", 1, 0, "false")
        ipc("grinder", "cell", 2, "snare", 1, 1, "false")
        settle()
        check("pat snare 2 ..xxxxxxxxxxxxxx" in lines(), "two quick clicks on the drop's own fill both land")
        # a fill of its own for a bar, and away again
        ipc("grinder", "fill", 0, "snare", 1)
        settle()
        check(any(l.startswith("pat snare 2 ....x.......x...") for l in lines()[:drop]), "right-click makes a fill for that bar in main")
        ipc("grinder", "fill", 0, "snare", 1)
        settle()
        check(not any(l.startswith("pat snare 2 ") for l in lines()[:lines().index("section intro")]), "and right-click again takes it away")
        # mute in a section, unmute what the groundwork... here: the intro mutes kick; M there takes it back out
        ipc("grinder", "mute", 1, "kick")
        settle()
        body = lines()
        check(not any(l.strip() == "mute kick" for l in body), "M on a row the section mutes un-mutes it there")
        ipc("grinder", "mute", 2, "hat")
        settle()
        body = lines()
        check(body.index("mute hat") > body.index("section drop"), "M in the drop mutes it in the drop only")
        # values per section
        ipc("grinder", "value", 2, "bpm", "260")
        settle()
        body = lines()
        check(body[body.index("section drop") + 1] == "bpm 260" and body[0] == "bpm 200", "BPM in a section is that section's")
        # the song strip
        ipc("grinder", "append", "intro")
        settle()
        check("song intro drop intro" in lines(), "+ appends a part to the song")
        ipc("grinder", "move", 2, -1)
        settle()
        check("song intro x2 drop" in lines(), "◂ moves it (a section twice in a row is written x2)")
        ipc("grinder", "remove", 0)
        settle()
        check("song intro drop" in lines(), "right-click takes a part out")
        ipc("grinder", "section", "outro")
        s = settle(lambda s: "outro" in s.get("sections", []))
        check(s.get("order") == ["intro", "drop", "outro"] and "section outro" in lines(), "+ SECTION adds a section and puts it in the song")
        check(not s.get("errors"), "the edited script has no errors: " + json.dumps(s.get("errors")))

        # playing: ticks for the song, then the drop looped on its own
        ipc("grinder", "play")
        s = settle(lambda s: len(s.get("ticks", [])) > 0, tries=40)
        check(s.get("running") and s["ticks"] and s["ticks"][0]["name"] in ("intro", "drop", "outro"), "playing the song gives ticks with the section")
        ipc("grinder", "mode", "section", "drop")
        time.sleep(4)
        s = state()
        check(s.get("mode") == "section" and s["ticks"] and all(t["name"] == "drop" for t in s["ticks"][-2:]), "LOOP DROP switches to the drop at the next bar")
        ipc("grinder", "stop")
        time.sleep(0.5)
        check(not state().get("running"), "stop stops")

    print("grinder panel: " + ("all good" if not failures else f"{len(failures)} failed"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
