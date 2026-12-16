"""Validate the launcher entries and run them via GIO against a recording terminal."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="Weles apps ") as tmp:
    base = Path(tmp)
    env = dict(PATH=f"{tmp}:/usr/bin:/bin", HOME=tmp, XDG_DATA_HOME=tmp, XDG_RUNTIME_DIR=tmp, LANG="C.UTF-8")
    terminal = base / "alacritty"
    terminal.write_text("""#!/usr/bin/python3
import json, os, sys
from pathlib import Path
Path(os.environ['HOME'], 'argv').write_text(json.dumps(sys.argv[1:]))
""")
    terminal.chmod(0o755)

    def cli(*args, ok=True):
        result = subprocess.run(["fish", root/"scripts/zoria.fish", "tapp", *args],
                                env=env, text=True, capture_output=True, timeout=10)
        assert (result.returncode == 0) == ok, (result.stderr, args)
        return result.stdout.strip()

    name = "Mój terminal"
    args = ["a b", "100%", "$HOME", "a;b", 'a"b', "c\\d", "`date`"]
    cli("add", name, "--icon", "utilities-terminal", "printf", *args)
    assert cli("list") == name
    cli("add", name, "ls", ok=False)
    cli("add", "Injected\nExec=ls", "ls", ok=False)
    cli("add", "Missing", "missing-command-163", ok=False)
    entry, = (base/"applications").glob("*.desktop")
    subprocess.run(["desktop-file-validate",entry], env=env, check=True)
    subprocess.run(["gio","launch",entry], env=env, check=True, timeout=5)
    record = base/"argv"
    for _ in range(100):
        if record.exists():
            break
        time.sleep(.02)
    argv = json.loads(record.read_text())
    assert argv[:4] == ["--class",entry.stem,"--title",name], argv
    assert argv[argv.index("-e")+1:] == ["/usr/bin/printf",*args], argv
    cli("remove",name)
    assert not entry.exists()
    cli("weles")
    assert cli("list") == "Weles TUI"
    entry = next((base/"applications").glob("*.desktop")).read_text()
    assert "--tui" in entry and "Icon=revish-weles" in entry.splitlines()
    cli("remove","Weles TUI")
    print("TUI launcher passed")
