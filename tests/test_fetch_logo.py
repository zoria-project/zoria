#!/usr/bin/env python3
"""The fetch's logo follows the preset (services/FetchLogo.qml, integrations/fastfetch/logos): each head has one, a
sub-preset takes its head's unless it has its own, every logo fits beside the fetch (at most 44 columns), and the shell
writes it in the preset's colours; config.presetFetch off takes it away (the hare is back).

    python3 tests/test_fetch_logo.py           the files only
    python3 tests/test_fetch_logo.py --live    also a private session per preset (Hyprland)
"""
import json
import re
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
            if out.with_name("fetch.jsonc").exists():
                bad.append(f"{preset}: presetFetch off left fetch.jsonc (your own fastfetch config would not come back)")
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "desk", "set", "presetFetch", "true"], env=env, capture_output=True)
            for _ in range(20):
                if out.exists() and out.with_name("fetch.jsonc").exists():
                    break
                time.sleep(0.5)
            if not (out.exists() and out.with_name("fetch.jsonc").exists()):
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
