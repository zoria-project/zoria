"""labwc-config: labwc's configuration (revish-helper labwc)."""
from _helper import call


def defaults():
    return call("labwc.defaults")


def load():
    return call("labwc.load")


def update(changes):
    return call("labwc.update", changes)


def follow_theme(name, palette=None):
    call("labwc.follow_theme", name, palette)
