"""The light private session of the behaviour tests: since labwc was dropped (2026-12-16; ROADMAP 184) it is a headless
Wayfire of its own (tests/wsession.py), the compositor ZORIA is made for. The name and the call stay, so every test
written against it runs unchanged:

    with session("RIO") as env: ...        # env: for qs ipc, grim, wtype, clients

`renderer` is accepted and ignored (labwc could draw with pixman; Wayfire draws with the render node).
Nothing here joins a running desktop.
"""
import contextlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402,F401  (tests reach it as lsession.wl)
import wsession  # noqa: E402
from shots import ROOT  # noqa: E402,F401  (tests import ROOT from here)

ipc = wsession.ipc


@contextlib.contextmanager
def session(preset, extra=None, renderer="pixman", env_extra=None, outputs=1):
    # TZ=UTC as the labwc session had it: tests compare the shell's clock with their own in UTC
    with wsession.session(preset, extra=extra, outputs=outputs, env_extra={"TZ": "UTC", **(env_extra or {})}) as env:
        yield env
