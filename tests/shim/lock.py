"""lock: the lock screen (revish-helper)."""
from pathlib import Path

import tokens as _tokens
from _helper import ROOT, call


def render(preset, root=ROOT):
    return call("lock.render", preset, str(root), _tokens.PALETTE)


def apply(preset, config_home, root=ROOT):
    return Path(call("lock.apply", preset, str(config_home), str(root), _tokens.PALETTE))
