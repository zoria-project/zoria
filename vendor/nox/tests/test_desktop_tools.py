"""The desktop's abilities as tools of their own (src/desktop.hpp), and what a coding job starts from (src/project.hpp):
the engine with a stand-in for the model, and this test in the place of the desktop."""
import json
import subprocess
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_engine as base  # noqa: E402

PAGE = """# desktop
## windows
1. [x] firefox — "news"
2. [ ] foot — "sh"

## actions you may ask for (the user approves each)
```zoria
ui:night  # night light
theme:next  # next colour pack
panel:net  # FATHOM — panel
workspace:1  # go to workspace 1
window:focus:N  # bring window N of the list above to the front (also window:minimize:N, window:close:N)
launch:ID  # start an installed application by its id, for example launch:firefox
theme:NAME  # wear colours that are there already, by name, one of: GHOST, SLAB WORKSPACE, GRUVBOX
preset:NAME  # change the whole look (shapes, icons, colours), one of: GHOST, SLAB WORKSPACE
palette:NAME bg=#RRGGBB fg=#RRGGBB accent=#RRGGBB  # make NEW colours
timer:TIME NAME  # start a timer, for example timer:25m tea; timer:stop NAME ends one
volume:N  # the sound: 0 to 100, +10, -10, mute or unmute
download:URL  # fetch a film, a file or a torrent with SIPHON
tell:PART  # read more about the desktop, no approval needed, one of: system, sound, today
task:WORDS  # only when the user asks you to remember something
```
"""


class Tools(base.Engine):
    def names(self, request):
        return [f["function"]["name"] for f in request["tools"]]

    def calls(self, *calls, page=PAGE, mode="desktop"):
        """what the desktop is asked to do for each call, and what the model was told"""
        server, nox, _ = self.start([*({"tool": t, "args": a} for t, a in calls), {"content": "done"}], "--mode", mode)
        asked, did = [], []
        nox.cmd(cmd="send", text="go", desktop=page)
        while True:
            ev = nox.until(lambda e: e["ev"] in ("approve", "ask", "action", "tell", "done"))[-1]
            if ev["ev"] == "done":
                break
            if ev["ev"] == "approve":
                asked.append((ev["name"], ev["args"].get("action")))
                nox.cmd(cmd="approve", id=ev["id"], answer="once")
            elif ev["ev"] == "action":
                did.append(ev["action"])
                nox.cmd(cmd="result", id=ev["id"], ok=True, text="done")
            else:
                did.append("tell " + ev["part"])
                nox.cmd(cmd="result", id=ev["id"], ok=True, text="cpu 7%")
        said = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]
        return server, asked, did, said

    def test_the_desktop_names_what_there_is_to_choose(self):
        server, *_ = self.calls()
        tools = {f["function"]["name"]: f["function"]["parameters"]["properties"] for f in server.requests[0]["tools"]}
        self.assertEqual(self.names(server.requests[0])[0], "new_theme")               # its own come first
        self.assertEqual(tools["theme"]["name"]["enum"], ["GHOST", "SLAB WORKSPACE", "GRUVBOX"])
        self.assertEqual(tools["preset"]["name"]["enum"], ["GHOST", "SLAB WORKSPACE"])
        self.assertEqual(tools["desktop"]["action"]["enum"], ["ui:night", "theme:next", "panel:net", "workspace:1"])
        self.assertEqual(tools["look_up"]["part"]["enum"], ["system", "sound", "today"])
        self.assertTrue({"window", "open_app", "remember", "timer", "volume", "download"} <= set(tools))

    def test_each_becomes_one_action_and_each_is_asked_for(self):
        want = [
            (("new_theme", {"name": "Violet Hour", "background": "#120A1C", "foreground": "ece4f7", "accent": "#b388ff", "error": "#f66"}), "palette:Violet Hour bg=#120a1c fg=#ece4f7 accent=#b388ff critical=#f66"),
            (("theme", {"name": "gruvbox"}), "theme:GRUVBOX"),
            (("preset", {"name": "slab_workspace"}), "preset:SLAB WORKSPACE"),
            (("window", {"op": "close", "number": 2}), "window:close:2"),
            (("open_app", {"app": "firefox"}), "launch:firefox"),
            (("remember", {"what": "call the bank 14:30", "tomorrow": True}), "task:tomorrow call the bank 14:30"),
            (("timer", {"time": "25 m", "name": "tea"}), "timer:25m tea"),
            (("timer", {"name": "tea", "stop": True}), "timer:stop tea"),
            (("volume", {"to": "+10"}), "volume:+10"),
            (("download", {"url": "https://example.org/a.iso"}), "download:https://example.org/a.iso"),
            (("desktop", {"action": "ui:night"}), "ui:night"),
            (("desktop", {"action": "window:focus:1"}), "window:focus:1"),
        ]
        _, asked, did, _ = self.calls(*(w[0] for w in want))
        self.assertEqual(did, [w[1] for w in want])
        self.assertEqual(asked, [("desktop", w[1]) for w in want])                     # never one without your yes

    def test_what_cannot_be_is_said_to_the_model_and_never_put_before_you(self):
        _, asked, did, said = self.calls(
            ("theme", {"name": "Aurora"}), ("window", {"op": "close", "number": 9}), ("desktop", {"action": "workspace:7"}),
            ("desktop", {"action": "cmd:rm -rf /"}), ("new_theme", {"name": "x", "background": "dark violet", "foreground": "#fff", "accent": "#fff"}),
            ("new_theme", {"name": "a, b; c", "background": "#000", "foreground": "#fff", "accent": "#fff"}), ("look_up", {"part": "passwords"}))
        self.assertEqual((asked, did), ([], []))
        self.assertIn("new_theme", said[0])
        self.assertIn("1 to 2", said[1])
        self.assertIn("Near it: workspace:1", said[2])
        self.assertIn("not an action this desktop offers", said[3])
        self.assertIn("#RRGGBB", said[4])
        self.assertIn("short name", said[5])
        self.assertIn("system, sound, today", said[6])

    def test_reading_more_needs_no_yes(self):
        _, asked, did, said = self.calls(("look_up", {"part": "system"}))
        self.assertEqual((asked, did, said), ([], ["tell system"], ["cpu 7%"]))

    def test_an_older_desktop_still_has_its_one_tool(self):
        server, asked, did, _ = self.calls(("desktop", {"action": "anything:1"}), page="# desktop\n- firefox")
        self.assertEqual([n for n in self.names(server.requests[0]) if n in ("theme", "new_theme", "window", "desktop")], ["desktop"])
        self.assertEqual(did, ["anything:1"])


class Code(base.Engine):
    def first(self, *extra, reply=({"content": "ok"},)):
        server, nox, _ = self.start([*reply, {"content": "ok"}], "--mode", "code", *extra)
        self.turn(nox, "fix it", desktop=PAGE)
        self.turn(nox, "go on", desktop=PAGE)
        return server

    def test_it_starts_from_the_project_and_not_from_the_desktop(self):
        (self.ws / "tests").mkdir()
        (self.ws / "tests/test_a.py").write_text("")
        (self.ws / "Makefile").write_text("CC := gcc\nall: a\ncheck:\n\ttrue\n")
        (self.ws / "AGENTS.md").write_text("Tabs, never spaces.")
        git = ["git", "-C", str(self.ws), "-c", "user.name=a", "-c", "user.email=a@b", "-c", "commit.gpgsign=false", "-c", "init.defaultBranch=trunk"]
        for c in (["init", "-q"], ["add", "Makefile"], ["commit", "-q", "-m", "First words"]):
            subprocess.run([*git, *c], check=True)
        server = self.first()
        system, first = (m["content"] for m in server.requests[0]["messages"][:2])
        self.assertIn("coding agent", system)
        for s in ("[project]", "name: work", "make: all, check", "tests/: test_a.py", "Tabs, never spaces.", "notes.txt"):
            self.assertIn(s, first)
        if base.bwrap_works():
            for s in ("branch: trunk", "?? AGENTS.md"):
                self.assertIn(s, first)
        self.assertNotIn("[desktop.md]", json.dumps(server.requests))
        self.assertEqual(json.dumps(server.requests[1]["messages"]).count("[project]"), json.dumps(server.requests[0]["messages"]).count("[project]"))       # once, not with every message
        offered = {f["function"]["name"] for f in server.requests[0]["tools"]}
        self.assertTrue({"read", "ls", "grep", "edit", "write", "bash", "ask", "tasks"} <= offered and not {"desktop", "zoria", "new_theme", "window"} & offered, offered)

    def test_the_desktop_is_not_its_business(self):
        server = self.first(reply=({"tool": "desktop", "args": {"action": "ui:night"}}, {"content": "ok"}))
        self.assertIn("not part of a coding job", [m["content"] for m in server.requests[1]["messages"] if m["role"] == "tool"][0])


@unittest.skipUnless(base.bwrap_works(), "no bubblewrap here")
class Workbench(base.Engine):
    """gcc, clang, fish and python as tools: each is one command, shown as it runs; a check needs no yes."""

    def job(self, *calls, answer="once", extra=()):
        server, nox, _ = self.start([*({"tool": t, "args": a} for t, a in calls), {"content": "done"}], "--mode", "code", *extra)
        asked = []

        def say(ev):
            asked.append(ev["args"].get("cmd"))
            nox.cmd(cmd="approve", id=ev["id"], answer=answer)
        self.turn(nox, "go", say)
        return server, asked, [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]

    def test_it_is_told_what_is_installed(self):
        server, *_ = self.job()
        system = server.requests[0]["messages"][0]["content"]
        offered = {f["function"]["name"]: f["function"]["parameters"]["properties"] for f in server.requests[0]["tools"]}
        for program, tool in (("gcc", "compile"), ("clang", "compile"), ("fish", "fish"), ("python3", "python"), ("bash", "check")):
            if Path("/usr/bin", program).exists():
                self.assertRegex(system, rf"[ :]{program} \d+\.\d+")
                self.assertIn(tool, offered)
        self.assertEqual(offered["compile"]["compiler"]["enum"], [c for c in ("gcc", "g++", "clang", "clang++") if Path("/usr/bin", c).exists()])

    def test_both_compilers(self):
        (self.ws / "a.cpp").write_text('#include <iostream>\nint main(int n, char** v) { std::cout << "hi " << (n > 1 ? v[1] : "") << __VERSION__; }\n')
        (self.ws / "b.c").write_text('#include <stdio.h>\nint main(void) { int unused; puts("plain"); }\n')
        _, asked, said = self.job(("compile", {"files": "a.cpp", "compiler": "gcc", "flags": "-std=c++20", "run": True, "args": "you"}),
                                  ("compile", {"files": ["a.cpp"], "compiler": "clang++", "run": True}), ("compile", {"files": "b.c", "run": True}), ("compile", {"files": "../x.c"}))
        self.assertEqual(asked[0], "g++ -Wall -Wextra -g '-std=c++20' './a.cpp' -o /tmp/program && /tmp/program 'you'")
        self.assertEqual(len(asked), 3)
        self.assertIn("hi you", said[0])
        self.assertIn("Clang", said[1])
        self.assertTrue("plain" in said[2] and "unused" in said[2], said[2])
        self.assertIn("not in the workspace", said[3])
        self.assertEqual({p.name for p in self.ws.iterdir()}, {"a.cpp", "b.c", "notes.txt"})      # nothing is left behind

    def test_a_check_reads_only_and_needs_no_yes(self):
        ran = self.ws / "ran"
        files = {"good.py": f"open({str(ran)!r}, 'w')\n", "bad.py": "def f(:\n", "good.fish": "function a; echo hi; end\n", "bad.fish": "function a; echo hi\n",
                 "bad.sh": "if true; then\n", "bad.cpp": "int main() { return x; }\n", "good.c": "int main(void) { return 0; }\n", "bad.json": "{,}", "tool": "#!/bin/sh\nif\n", "a.xyz": "?"}
        for name, text in files.items():
            (self.ws / name).write_text(text)
        _, asked, said = self.job(*(("check", {"path": n}) for n in files), ("check", {"path": "/etc/passwd"}), ("check", {"path": "good.c", "flags": "-fplugin=./evil.so"}))
        self.assertEqual(asked, [])
        self.assertFalse(ran.exists())
        for n, text in zip(files, said):
            if n.startswith("good"):
                self.assertEqual(text, "no mistakes found in " + n)
            else:
                self.assertNotIn("no mistakes", text, n)
        self.assertIn("undeclared", said[5])
        self.assertIn("no file in the workspace", said[-2])
        self.assertIn("use compile", said[-1])
        self.assertEqual({p.name for p in self.ws.iterdir()}, {*files, "notes.txt"})

    @unittest.skipUnless(Path("/usr/bin/fish").exists(), "no fish here")
    def test_fish_and_python_in_their_own_language(self):
        _, asked, said = self.job(("fish", {"cmd": "for i in (seq 2); echo \"it's $i\"; end"}), ("python", {"code": "print('a' * 3,\n  6 * 7)"}))
        self.assertTrue(asked[0].startswith("fish --no-config -c ") and asked[1].startswith("python3 -c "), asked)
        self.assertIn("it's 1\nit's 2", said[0])
        self.assertIn("aaa 42", said[1])

    def test_the_settings_still_rule(self):
        server, asked, said = self.job(("compile", {"files": "notes.txt"}), ("check", {"path": "notes.txt"}), extra=("--exec", "never"))
        self.assertEqual(asked, [])
        self.assertFalse({"bash", "fish", "python", "compile", "check"} & {f["function"]["name"] for f in server.requests[0]["tools"]})
        self.assertTrue(all(t.startswith("error") for t in said), said)
        _, asked, said = self.job(("python", {"code": "print(1)"}), answer="deny")
        self.assertIn("user denied", said[0])


# the tests of the engine itself run from their own file
for c in (Tools, Code, Workbench):
    for n in dir(base.Engine):
        if n.startswith("test_") and n not in c.__dict__:
            setattr(c, n, None)

if __name__ == "__main__":
    unittest.main()
