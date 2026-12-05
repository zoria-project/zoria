"""apply: applying a preset (revish-helper apply, and its functions through testcall)."""
import json
import os
from pathlib import Path

import tokens as _tokens
from _helper import ROOT, call, run
from tokens import tokens  # noqa: F401  (apply.tokens, as the Python module had it)


def tokens_key(name):
    return call("apply.tokens_key", name)


def options():
    return call("apply.options")


def compositor_options(t, o, compositor):
    return call("apply.compositor_options", t, o, compositor)


def with_options(t, compositor=""):
    return call("apply.with_options", t, compositor)


def apply(compositor, preset, out=None, dry_run=False, plugins=()):
    return tuple(call("apply.apply", compositor, preset, str(out) if out else None, dry_run, list(plugins), _tokens.PALETTE))


def live(compositor, action, value, palette=None):
    call("apply.live", compositor, action, value, palette)


def main(argv=None):
    r = run("apply", *(argv or []), check=False, env=os.environ.copy())
    return r.returncode
