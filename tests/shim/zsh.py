"""zsh: the zsh directory of a profile and the prompt (revish-helper)."""
from pathlib import Path

import tokens as _tokens
from _helper import call


def prompt(preset):
    return call("zsh.prompt", preset, _tokens.PALETTE)


def apply(preset, config_home):
    return Path(call("zsh.apply", preset, str(config_home), _tokens.PALETTE))
