"""bash: the bash prompt (revish-helper)."""
from pathlib import Path

import tokens as _tokens
from _helper import call


def prompt(preset):
    return call("bash.prompt", preset, _tokens.PALETTE)


def apply(preset, config_home):
    return Path(call("bash.apply", preset, str(config_home), _tokens.PALETTE))
