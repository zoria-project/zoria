"""terminal_palette: the terminal colours (revish-helper terminal)."""
from _helper import call


def palette(bg, fg, accent, critical, amber):
    return call("terminal.palette", bg, fg, accent, critical, amber)


def contrast(a, b):
    return call("terminal.contrast", a, b)


def toml(p):
    return call("terminal.format", "toml", p)


def osc(p):
    return call("terminal.format", "osc", p)


def fish(p):
    return call("terminal.format", "fish", p)


def foot(p):
    return call("terminal.format", "foot", p)


def kitty(p):
    return call("terminal.format", "kitty", p)
