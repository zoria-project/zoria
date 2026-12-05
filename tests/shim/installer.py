"""installer: the pieces of revish-helper install the tests look at."""
from pathlib import Path

from _helper import call

HOOK = call("installer.HOOK")


def stage_hook():
    return Path(call("installer.stage_hook"))


def root_commands(missing_required, missing, comps):
    cmds, left = call("installer.root_commands", list(missing_required), list(missing), list(comps))
    return cmds, left
