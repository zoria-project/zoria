"""presets: the built-in presets as data (presets/*.json, through revish-helper)."""
from _helper import call


def load():
    return call("presets.load")


def variants():
    return call("presets.variants")


def names():
    return call("presets.names")


def public(name):
    return call("presets.public", name)


def bundle(name):
    return call("presets.bundle", name)
