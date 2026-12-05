"""session_profile: the sessions' private profiles (revish-helper profile)."""
from pathlib import Path

from _helper import call


def prepare(name=None):
    return Path(call("session_profile.prepare", name))
