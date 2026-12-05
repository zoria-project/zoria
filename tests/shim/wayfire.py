"""wayfire: the Wayfire adapter (revish-helper)."""
from _helper import ROOT, call

BEGIN = call("wayfire.BEGIN")


def render(t, shortcuts=None, root=None, tiled_plugin=True, ipc_script=None, extra_plugins=(), autostart=True, deco=None):
    return tuple(call("wayfire.render", t, shortcuts, str(root or ROOT), tiled_plugin, list(extra_plugins), autostart, deco))


def install(text, path, keep_user_plugins=False):
    return call("wayfire.install", text, str(path), keep_user_plugins)


def title_colours(t):
    return tuple(call("wayfire.title_colours", t))


def _contrast(a, b):
    return call("wayfire._contrast", a, b)


def color(c):
    return call("wayfire.color", c)


def deco_conf(t):
    return call("wayfire.deco_conf", t)
