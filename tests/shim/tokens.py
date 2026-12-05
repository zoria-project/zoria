"""tokens: the frame tokens and toolkit schemes (assets/frames.json, through revish-helper)."""
import json as _json

from _helper import ROOT, call

_DATA = call("tokens.data")
DEFAULT = _DATA["default"]
PRESETS = _DATA["presets"]
PUBLIC_NAMES = _DATA["publicNames"]
ALIASES = _DATA["aliases"]
SCHEMES = _DATA["schemes"]
PHOSPHORS = _DATA["phosphors"]
PALETTE = None                                  # a colour pack or the wallpaper's colours, as the shell sends them


def _same(result, *candidates):
    """The object the Python returned unchanged, when the C++ returns the same values (assertIs in the tests)."""
    for c in candidates:
        if c is not None and result == c:
            return c
    for v in SCHEMES.values():
        if result == v:
            return v
    return result


def tokens(preset):
    return call("tokens.tokens", preset)


def public_name(key):
    return call("tokens.public_name", key)


def public_slug(key):
    return call("tokens.public_slug", key)


def variants():
    data = _json.loads((ROOT / "assets/frame-variants.json").read_text())
    return {v["name"].lower(): v for v in data["variants"]}


def with_variant(t, name):
    return call("tokens.with_variant", t, name)


def clean_palette(pal):
    return call("tokens.clean_palette", pal)


def use_palette(pal):
    global PALETTE
    PALETTE = clean_palette(pal) if pal else None


def scheme(preset):
    key, sc = call("tokens.scheme", preset, PALETTE)
    return key, _same(sc) if PALETTE is None else sc


def with_phosphor(sc, name):
    return _same(call("tokens.with_phosphor", sc, name), sc)


def with_appearance(key, sc, appearance):
    return _same(call("tokens.with_appearance", key, sc, appearance, PALETTE), sc)
