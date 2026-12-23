#!/usr/bin/env python3
"""The fetch's logo follows the preset (services/FetchLogo.qml, integrations/fastfetch/logos): each head has one, a
sub-preset takes its head's unless it has its own, every logo fits beside the fetch (at most 44 columns), and the shell
writes it in the preset's colours; config.presetFetch off takes it away (the hare is back).

    python3 tests/test_fetch_logo.py           the files only
    python3 tests/test_fetch_logo.py --live    also a private session per preset (Hyprland)
"""
import json
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOGOS = ROOT / "integrations/fastfetch/logos"


def plain(text):
    return re.sub(r"\$\d|\x1b\[[0-9;]*m", "", text)


class Files(unittest.TestCase):
    def test_every_head_has_a_logo_that_fits(self):
        table = json.loads((LOGOS / "logos.json").read_text())["logos"]
        heads = [json.loads((ROOT / f"presets/{s}.json").read_text()) for s in json.loads((ROOT / "presets/index.json").read_text())]
        for p in heads:
            if "variantOf" not in p:
                self.assertIn(p["name"], table, p["name"])
        for name, e in table.items():
            text = (LOGOS / e["file"]).read_text()
            lines = plain(text).splitlines()
            self.assertLessEqual(max(len(l) for l in lines), 44, name)
            self.assertLessEqual(len(lines), 24, name)
            for n in set(re.findall(r"\$(\d)", text)):
                self.assertIn(n, e["colors"], f"{name}: ${n} has no colour")
            self.assertTrue(set("".join(lines)) <= {chr(c) for c in range(0x2800, 0x2900)}, name)   # braille only

    def test_the_fetch_prints_it_and_falls_back_to_the_hare(self):
        conf = (ROOT / "integrations/fastfetch/config.jsonc").read_text()
        self.assertIn('"type": "command-raw"', conf)
        self.assertIn("$HOME/.cache/zoria/fetch-logo.txt", conf)
        self.assertIn("$XDG_CONFIG_HOME/fastfetch/hare.txt", conf)
        self.assertNotIn("Z A I A C", conf)

    def test_without_a_preset_it_is_the_hare_and_never_your_own_fetch(self):
        qml = (ROOT / "services/FetchLogo.qml").read_text()
        self.assertIn('Quickshell.shellPath("integrations/fastfetch/hare.txt"), colors: { "1": "fg", "2": "accent" }', qml)
        self.assertIn("logos[p.variantOf] : hare", qml)
        self.assertIn("split('$XDG_CONFIG_HOME/fastfetch/hare.txt').join(Quickshell.shellPath(", qml)   # the copy's fallback is the shell's hare

    def test_a_test_session_leaves_the_real_logo_alone(self):
        qml = (ROOT / "services/FetchLogo.qml").read_text()
        self.assertIn('Quickshell.env("ZORIA_TEST") === "1" ? ""', qml)
        self.assertIn('if (target === "") return', qml)

    def test_fish_runs_the_preset_fetch_while_it_is_on_and_yours_otherwise(self):
        import os
        home = Path(tempfile.mkdtemp(prefix="zoria-fetchfish-"))
        stub = home / "bin"
        stub.mkdir()
        (stub / "fastfetch").write_text("#!/bin/sh\necho \"$@\"\n")
        (stub / "fastfetch").chmod(0o755)
        env = {**os.environ, "HOME": str(home), "PATH": f"{stub}:{os.environ['PATH']}"}
        conf = ROOT / "integrations/fish/conf.d/zoria.fish"
        run = lambda *a: subprocess.run(["fish", "--no-config", "-c", f"source {conf}; fastfetch " + " ".join(a)],
                                        env=env, capture_output=True, text=True).stdout.strip()
        self.assertEqual(run(), "")                                       # off: yours, untouched
        (home / ".cache/zoria").mkdir(parents=True)
        (home / ".cache/zoria/fetch.jsonc").write_text("{}")
        self.assertEqual(run(), f"--config {home}/.cache/zoria/fetch.jsonc")
        self.assertEqual(run("-c", "mine.jsonc"), "-c mine.jsonc")       # a config of yours named wins


def frame(name, gpus=2, logo=True):
    """The framed config of a preset, as the shell writes it (services/fetchFrame.js), and its first line."""
    e = json.loads((LOGOS / "logos.json").read_text())["logos"][name]
    spec = {**{k: e["look"][k] for k in ("layout", "frame", "bar")}, "gpus": gpus, "logo": (LOGOS / e["file"]).read_text(),
            "logoCommand": f"sed 's/\\$[0-9]//g' '{LOGOS / e['file']}'" if logo else "", "inks": {k: "1;2;3" for k in ("edge", "key", "dim", "off")}}
    code = ("const vm=require('vm'),fs=require('fs'),c=vm.createContext({});"
            "vm.runInContext(fs.readFileSync(process.argv[1],'utf8').replace('.pragma library',''),c);process.stdout.write(c.config(JSON.parse(process.argv[2])))")
    text = subprocess.run(["node", "-e", code, str(ROOT / "services/fetchFrame.js"), json.dumps(spec)], capture_output=True, text=True, check=True).stdout
    return text


@unittest.skipUnless(shutil.which("node"), "needs node")
class Frames(unittest.TestCase):
    names = list(json.loads((LOGOS / "logos.json").read_text())["logos"])
    chosen = {"GHOST": "plates", "PORCELAIN": "plates", "REDLINE": "spine", "CIRRUS": "card", "STANDARD": "card", "VESPER": "card"}   # the user, 2026-12-23

    def test_the_layouts_the_user_chose(self):
        table = json.loads((LOGOS / "logos.json").read_text())["logos"]
        for name, layout in self.chosen.items():
            self.assertEqual(table[name]["look"]["layout"], layout, name)

    def test_every_frame_is_straight_and_every_fact_inside_it(self):
        for name in self.names:
            for gpus in (1, 2):
                text = frame(name, gpus)
                full, bare = map(int, re.match(r"// (\d+) (\d+)\n", text).groups())
                conf = json.loads(text.split("\n", 1)[1])
                rows = [re.sub(r"\x1b\[[0-9;]*m", "", m["format"]) for m in conf["modules"] if m["type"] == "custom" and "\x1b8" not in m["format"] and "\x1b7" not in m["format"]]
                drawn = [r[:-1] for r in rows if r.strip()]
                layout = json.loads((LOGOS / "logos.json").read_text())["logos"][name]["look"]["layout"]
                if layout == "card":
                    self.assertEqual({len(r) for r in drawn}, {bare}, name)
                if layout == "plates":
                    self.assertEqual({len(r) for r in drawn[:-1]}, {bare}, name)       # the colours under it are shorter
                height = len(rows) - 1                                                 # and one empty line to come back to
                self.assertGreaterEqual(height, len(plain((LOGOS / json.loads((LOGOS / "logos.json").read_text())["logos"][name]["file"]).read_text()).rstrip("\n").splitlines()), name)
                for m in conf["modules"]:
                    if m["type"] == "custom":
                        continue
                    up = int((re.search(r"\x1b8\x1b\[(\d+)A", m["format"]) or [0, 0])[1])
                    col = int(re.search(r"\x1b\[(\d+)C", m["format"])[1])
                    self.assertTrue(m["format"].endswith("\x1b8"), f"{name}: {m['type']} leaves the cursor where the next line would wipe the logo")
                    row = rows[height - 1 - up]
                    if m["type"] != "title":
                        self.assertEqual(row[col:col + 4].strip(), "", f"{name}: {m['type']} is written over something: {row!r}")
                self.assertEqual(sum(m["type"] == "gpu" for m in conf["modules"]), gpus)

    def test_without_its_logo_it_is_only_as_high_as_the_frame(self):
        height = lambda text: next(i for i, m in enumerate(json.loads(text.split("\n", 1)[1])["modules"]) if "\x1b7" in m["format"])
        for name in self.names:
            for gpus in (1, 2):
                whole, alone = frame(name, gpus), frame(name, gpus, logo=False)
                bare = whole.split("\n", 1)[0].split()[2]
                self.assertEqual(alone.split("\n", 1)[0], f"// {bare} {bare}", name)
                self.assertIsNone(json.loads(alone.split("\n", 1)[1])["logo"], name)
                self.assertLessEqual(height(alone), 19, name)
                self.assertLessEqual(height(alone), height(whole), name)
        self.assertLess(height(frame("REDLINE", logo=False)), height(frame("REDLINE")))        # its logo is the higher one

    def test_the_usual_terminal_of_80_columns_shows_all_but_the_widest_logo(self):
        for name in self.names:
            full, bare = map(int, frame(name).split("\n", 1)[0].split()[1:])
            self.assertLessEqual(bare, 48, name)
            if name != "REDLINE":
                self.assertLessEqual(full, 80, name)

    @unittest.skipUnless(shutil.which("fastfetch") and shutil.which("tmux"), "needs fastfetch and tmux")
    def test_a_terminal_shows_frame_and_logo_whole(self):
        for name in ("VESPER", "GHOST", "REDLINE", "SLAB WORKSPACE"):
            work = Path(tempfile.mkdtemp(prefix="zoria-frame-"))
            (work / "f.jsonc").write_text(frame(name))
            for before in ("true", "seq 60"):                           # also at the bottom of a full terminal, which scrolls
                sock = str(work / f"tmux-{before[:3]}")                 # its own: the one before may still be closing
                subprocess.run(["tmux", "-S", sock, "-f", "/dev/null", "new-session", "-d", "-x", "100", "-y", "45",
                                f"{before}; fastfetch --config {work}/f.jsonc; echo THE-PROMPT; sleep 20"], check=True)
                screen = ""
                for _ in range(60):
                    screen = subprocess.run(["tmux", "-S", sock, "capture-pane", "-p"], capture_output=True, text=True).stdout
                    if "THE-PROMPT" in screen:
                        break
                    time.sleep(0.2)
                subprocess.run(["tmux", "-S", sock, "kill-server"])
                logo = [l.strip("\u2800 ") for l in plain((LOGOS / json.loads((LOGOS / "logos.json").read_text())["logos"][name]["file"]).read_text()).splitlines()]
                for l in logo:
                    self.assertIn(l, screen, f"{name}, {before}: a line of the logo is gone")
                self.assertNotIn("{", screen, name)
                lines = screen.splitlines()
                at = next(i for i, l in enumerate(lines) if "THE-PROMPT" in l)
                self.assertTrue(lines[at - 1].strip(), f"{name}: the prompt comes right under it")
                for word in ("Kernel", "Shell", "CPU", "RAM", "Disk", "Uptime"):
                    self.assertRegex(screen, word + r" +\S", f"{name}: {word}")

    @unittest.skipUnless(shutil.which("fish") and shutil.which("script"), "needs fish and script")
    def test_fish_takes_the_frame_where_it_fits(self):
        home = Path(tempfile.mkdtemp(prefix="zoria-framefish-"))
        (home / "bin").mkdir()
        (home / "bin/fastfetch").write_text("#!/bin/sh\necho \"RAN $*\"\n")
        (home / "bin/fastfetch").chmod(0o755)
        cache = home / ".cache/zoria"
        cache.mkdir(parents=True)
        (cache / "fetch.jsonc").write_text("{}")
        (cache / "fetch-frame.jsonc").write_text("// 80 48\n{}\n")
        import os
        env = {**os.environ, "HOME": str(home), "PATH": f"{home}/bin:{os.environ['PATH']}", "TERM": "xterm-256color"}
        conf = ROOT / "integrations/fish/conf.d/zoria.fish"

        def run(cols, args="", tty=True, term="xterm-256color"):
            cmd = f"fish --no-config -c 'source {conf}; set -g COLUMNS {cols}; fastfetch {args}'"
            r = subprocess.run(["script", "-qec", cmd, "/dev/null"] if tty else ["sh", "-c", cmd], env={**env, "TERM": term}, stdin=subprocess.DEVNULL, capture_output=True, text=True)
            return next((l.strip()[4:].replace(str(cache) + "/", "") for l in r.stdout.splitlines() if "RAN" in l), r.stdout + r.stderr)
        self.assertEqual(run(80), "--config fetch-frame.jsonc")
        self.assertEqual(run(79), "--config fetch-frame.jsonc --logo none")
        (cache / "fetch-bare.jsonc").write_text("// 48 48\n{}\n")
        self.assertEqual(run(79), "--config fetch-bare.jsonc")
        self.assertEqual(run(80), "--config fetch-frame.jsonc")
        self.assertEqual(run(47), "--config fetch.jsonc")
        self.assertEqual(run(120, tty=False), "--config fetch.jsonc")                       # a pipe
        self.assertEqual(run(120, term="linux"), "--config fetch.jsonc")                    # the text console
        self.assertEqual(run(120, "--logo none"), "--config fetch.jsonc --logo none")       # options of yours
        (cache / "fetch-frame.jsonc").write_text("half written")
        self.assertEqual(run(120), "--config fetch.jsonc")


def live():
    sys.path.insert(0, str(ROOT / "tests"))
    from hsession import session
    bad = []
    out = Path(tempfile.mkdtemp(prefix="zoria-fetchlogo-")) / "logo.txt"
    for preset, file, ink in (("VESPER", "vesper.txt", "accent"), ("LANTERN", "rune.txt", "accent"), ("WARDEN", "standard.txt", "fg"),
                              ("REDLINE", "redline.txt", None), ("MY OWN LOOK", "../hare.txt", "fg")):
        # a preset of your own (or none the shell can name): the hare, still the shell's fetch, never your personal one
        base = preset if preset != "MY OWN LOOK" else "STANDARD"
        with session(base, extra={"config.presetName": preset}, env_extra={"ZORIA_FETCH_LOGO": str(out)}) as env:
            for _ in range(40):
                if out.exists():
                    break
                time.sleep(0.5)
            if not out.exists():
                bad.append(f"{preset}: nothing written")
                continue
            got = out.read_text()
            if plain(got).strip() != plain((LOGOS / file).read_text()).strip():
                bad.append(f"{preset}: not {file}")
            if "\x1b[38;2;" not in got:
                bad.append(f"{preset}: no colours")
            conf = out.with_name("fetch.jsonc")
            for _ in range(10):
                if conf.exists():
                    break
                time.sleep(0.5)
            if not conf.exists() or '"command-raw"' not in conf.read_text():
                bad.append(f"{preset}: no fetch.jsonc beside the logo (fish's fastfetch would not show the preset)")
            elif "$XDG_CONFIG_HOME/fastfetch/hare.txt" in conf.read_text() or str(ROOT / "integrations/fastfetch/hare.txt") not in conf.read_text():
                bad.append(f"{preset}: fetch.jsonc falls back to a hare in your own fastfetch folder")
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "desk", "set", "presetFetch", "false"], env=env, capture_output=True)
            for _ in range(20):
                if not out.exists():
                    break
                time.sleep(0.5)
            if out.exists():
                bad.append(f"{preset}: presetFetch off left the logo")
            if (out.with_name("fetch.jsonc").exists() or out.with_name("fetch-frame.jsonc").exists()):
                bad.append(f"{preset}: presetFetch off left fetch.jsonc (your own fastfetch config would not come back)")
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "desk", "set", "presetFetch", "true"], env=env, capture_output=True)
            for _ in range(20):
                if out.exists() and (out.with_name("fetch.jsonc").exists() and out.with_name("fetch-frame.jsonc").exists()):
                    break
                time.sleep(0.5)
            if not (out.exists() and (out.with_name("fetch.jsonc").exists() and out.with_name("fetch-frame.jsonc").exists())):
                bad.append(f"{preset}: presetFetch on again wrote nothing")
            out.unlink(missing_ok=True)
        print(("ok   " if not [b for b in bad if b.startswith(preset)] else "FAIL ") + preset)
    print("fetch logos: all good" if not bad else "\n".join(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    if "--live" in sys.argv:
        sys.argv.remove("--live")
        r = unittest.main(exit=False).result
        sys.exit(live() or (0 if r.wasSuccessful() else 1))
    unittest.main()
