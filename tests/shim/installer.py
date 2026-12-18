"""installer: the pieces of revish-helper install the tests look at."""
from pathlib import Path

from _helper import call

HOOK = call("installer.HOOK")
PAD_WAKE_RULE = call("installer.PAD_WAKE_RULE")         # the gamepad wake rule's place under /etc (ROADMAP 187)


def stage_hook():
    return Path(call("installer.stage_hook"))


def root_commands(missing_required, missing, comps, pad_wake=False):
    cmds, left = call("installer.root_commands", list(missing_required), list(missing), list(comps), bool(pad_wake))
    return cmds, left
