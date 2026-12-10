#!/usr/bin/env python3
"""The overview keys on Hyprland (ROADMAP 64), in a private nested Hyprland with the bindings ReviSH writes.
Hyprland 0.57 has no overview of its own and the plugin set pinned for it carries none either, so the shell's own
views stand in: Super+W is the window list (TASKS), Super+G the grid of workspaces, Super+D the bare desktop. Each
binding is found in Hyprland by its key and run by Hyprland; each view opens and the same binding closes it again.

    python3 tests/hypr_overview.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from hsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("standard", lua=True) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def inspect():
            try:
                return json.loads(ipc("action", "inspect") or "{}")
            except ValueError:
                return {}

        def hypr(*a):
            return subprocess.run(["hyprctl", *a], env=env, capture_output=True, text=True).stdout.strip()

        # Hyprland does not run bindings for keys that come from a test's virtual keyboard (they reach the focused
        # window only), so the key is not pressed here: the binding Hyprland holds for Super+KEY is looked up, and
        # Hyprland itself is told to do what it is bound to. What is not covered is the keyboard's own path to it.
        def super_(key):
            nonlocal_text = state["text"]
            held = [b for b in json.loads(hypr("binds", "-j") or "[]") if b.get("modmask") == 64 and b.get("key") == key]
            if not held:
                return False
            # (Hyprland's list of bindings names a Lua binding's action by a number, so its command is read from the
            # line that was loaded for this key)
            import re
            m = re.search(r'hl\.bind\("SUPER \+ ' + key + r'", hl\.dsp\.exec_cmd\("([^"]*)"\)\)', nonlocal_text)
            if not m:
                return False
            hypr("eval", f'hl.dispatch(hl.dsp.exec_cmd("{m.group(1)}"))')
            time.sleep(1.6)
            return True

        def tasks_open():
            return ipc("panel", "state", "windows") in ("true", "open", "1") or '"open":true' in ipc("panel", "state", "windows").replace(" ", "")

        # The nested Hyprland starts from a bare file: the bindings ReviSH wrote are loaded into it here. Each one would
        # run `qs -p <shell> ipc …`, which finds the newest shell of this configuration; so that a key pressed here can
        # never reach the user's own desktop, the copy loaded names this test's shell by its process.
        pid = env["REVISH_TEST_QS_PID"]
        loaded = 0
        loaded_text = ""
        state = {"text": ""}
        for f in sorted(Path(env["XDG_CONFIG_HOME"]).rglob("revish*.lua")):
            text = f.read_text().replace(f"qs -p {ROOT} ipc call", f"qs ipc --pid {pid} call")
            if "hl.bind(" not in text:
                continue
            binds_only = "\n".join(l for l in text.splitlines() if l.startswith("hl.bind(") and "qs ipc --pid" in l)
            copy = Path(env["XDG_STATE_HOME"]).parent / ("keys-" + f.name)
            copy.write_text(binds_only + "\n")
            out = hypr("eval", f'dofile("{copy}")')
            loaded += binds_only.count("hl.bind(")
            loaded_text += binds_only + "\n"
            state["text"] = loaded_text
        binds = json.loads(hypr("binds", "-j") or "[]")
        check(len(binds) > 10 and loaded > 10, f"the shell's key bindings are in the nested Hyprland ({len(binds)} bound)")
        version = hypr("version").splitlines()[0] if hypr("version") else "?"
        plugins = hypr("plugin", "list")
        print("note  " + version[:90])
        print("note  plugins loaded: " + (", ".join(l.split()[1] for l in plugins.splitlines() if l.startswith("Plugin ")) or "none"))
        check(hypr("configerrors") == "", "Hyprland takes ReviSH's configuration without a complaint")
        conf = "".join(p.read_text() for p in Path(env["XDG_CONFIG_HOME"]).rglob("revish*") if p.suffix == ".lua")
        check("ui:overview" in conf and "ui:grid" in conf and "ui:desktop" in conf, "Super+W, Super+G and Super+D are bound to the shell's views")

        for title in ("one", "two"):
            subprocess.Popen(["alacritty", "--title", title, "--class", title], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(2.5)
        check(inspect().get("windows") == 2, f"two windows are open ({inspect().get('windows')})")

        before = ipc("panel", "state", "windows")
        check(super_("w") and super_ is not None, "Hyprland holds a binding for Super+W")
        opened = ipc("panel", "state", "windows")
        check(opened != before, f"Super+W opens the window list (TASKS: {before!r} -> {opened!r})")
        subprocess.run(["grim", str(SHOTS / "hypr-overview-windows.png")], env=env)
        super_("w")
        check(ipc("panel", "state", "windows") == before, "and the same key closes it")

        super_("g")
        check(inspect().get("workspaceSwitcherOpen") is True, "Super+G opens the grid of workspaces")
        subprocess.run(["grim", str(SHOTS / "hypr-overview-grid.png")], env=env)
        super_("g")
        check(inspect().get("workspaceSwitcherOpen") is False, "and the same key closes it")

        def shown():
            return [c["title"] for c in json.loads(hypr("clients", "-j") or "[]") if not str(c.get("workspace", {}).get("name", "")).startswith("special")]

        super_("d")
        check(shown() == [], f"Super+D clears the desktop ({shown()})")
        super_("d")
        check(sorted(shown()) == ["one", "two"], f"and brings the windows back ({shown()})")
    print("hyprland overview: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
