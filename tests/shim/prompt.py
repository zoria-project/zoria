"""prompt: the fish prompt of the presets that have one (revish-helper)."""
import tokens as _tokens
from _helper import call, path


def apply(preset, config_home):
    return path(call("prompt.apply", preset, str(config_home), _tokens.PALETTE))
