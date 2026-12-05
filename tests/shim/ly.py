"""ly: the Ly login looks (assets/ly.json, through revish-helper)."""
import json as _json

from _helper import ROOT, call

SIMPLE = _json.loads((ROOT / "assets/ly.json").read_text())["simple"]


def keys(preset):
    return call("ly.keys", preset)


def lang(preset, base=None):
    return call("ly.lang", preset, base)


def full(preset, current=""):
    return call("ly.full", preset, current)


def parse(text):
    return call("ly.parse", text)
