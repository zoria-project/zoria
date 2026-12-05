"""sddm: the SDDM login screen (revish-helper)."""
from pathlib import Path

import tokens as _tokens
from _helper import call, path

INSTALLED = Path("/usr/share/sddm/themes/revish")


def conf(preset, phosphor=None, appearance=None, background=None):
    return call("sddm.conf", preset, phosphor, appearance, background, _tokens.PALETTE)


def stage(preset, dest):
    return Path(call("sddm.stage", preset, str(dest)))


def sync(preset, phosphor=None, appearance=None, installed=INSTALLED):
    return path(call("sddm.sync", preset, phosphor, appearance, _tokens.PALETTE, str(installed)))
