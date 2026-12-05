"""The way into bin/revish-helper for the stand-in modules: build it when its source is newer, call a hook, map errors."""
import json
import os
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HELPER = ROOT / "bin/revish-helper"
_built = False
ERRORS = {"KeyError": KeyError, "ValueError": ValueError, "RuntimeError": RuntimeError}


def build():
    global _built
    if not _built:
        subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True, capture_output=True)
        _built = True


def _plain(v):
    if isinstance(v, Path):
        return str(v)
    if isinstance(v, (list, tuple, set, frozenset)):
        return [_plain(x) for x in v]
    if isinstance(v, dict):
        return {k: _plain(x) for k, x in v.items()}
    return v


def call(name, *args, env=None):
    """One of the helper's functions by its Python name (testhooks.cpp); its exceptions come back as Python's."""
    build()
    r = subprocess.run([str(HELPER), "testcall", name], input=json.dumps(_plain(list(args))), capture_output=True, text=True,
                       env=env if env is not None else os.environ)
    try:
        out = json.loads(r.stdout)
    except ValueError:
        raise RuntimeError(f"revish-helper testcall {name}: {r.stdout[-300:]}{r.stderr[-300:]}") from None
    if "error" in out:
        raise ERRORS.get(out["error"], RuntimeError)(out["message"])
    return out["ok"]


def run(*args, check=True, env=None):
    """A helper command line, as the shell runs it."""
    build()
    return subprocess.run([str(HELPER), *map(str, args)], capture_output=True, text=True, check=check, env=env)


def path(s):
    return None if s is None else Path(s)
