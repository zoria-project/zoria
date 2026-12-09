"""app_entries: the menu entries and icons of DRAGNET and INDEX (revish-helper app-entries)."""
from pathlib import Path

from _helper import call

ENTRIES = tuple(call("app_entries.ENTRIES"))
ICONS = tuple(call("app_entries.ICONS"))


def install(root):
    return [Path(p) for p in call("app_entries.install", str(root))]


def remove():
    return [Path(p) for p in call("app_entries.remove")]
