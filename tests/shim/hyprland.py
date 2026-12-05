"""hyprland: the Hyprland adapter (revish-helper)."""
from pathlib import Path

from _helper import ROOT, call

LUA_BEGIN = call("hyprland.LUA_BEGIN")


def render(t, shortcuts=None, root=None, autostart=True):
    return tuple(call("hyprland.render", t, shortcuts, str(root or ROOT), autostart))


def render_lua(t, shortcuts=None, root=None, autostart=True, taken=frozenset()):
    return tuple(call("hyprland.render_lua", t, shortcuts, str(root or ROOT), autostart, [[sorted(m), k] for m, k in taken]))


def user_bound(text):
    return {(frozenset(m), k) for m, k in call("hyprland.user_bound", text)}


def install_lua(text, user_config):
    return call("hyprland.install_lua", text, str(user_config))


def install_session_lua(text, folder):
    return Path(call("hyprland.install_session_lua", text, str(folder)))


def lua_only():
    return call("hyprland.lua_only")


def color(c):
    return call("hyprland.color", c)
