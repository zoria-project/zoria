"""keys: the default key table (assets/keys.json) and the keyboard the sessions use (revish-helper)."""
import json as _json

from _helper import ROOT, call

_DATA = _json.loads((ROOT / "assets/keys.json").read_text())
DEFAULT_KEYS = [(k, tuple(a)) for k, a in _DATA["keys"]]
DEFAULT_BUTTONS = [(b, tuple(p), tuple(r)) for b, p, r in _DATA["buttons"]]


def merged(user=None):
    return [(k, tuple(a)) for k, a in call("keys.merged", user or [])]


def system_keyboard(path="/etc/X11/xorg.conf.d/00-keyboard.conf"):
    return call("keys.system_keyboard", str(path))


def session_input(user, system=None):
    return call("keys.session_input", user, system)
