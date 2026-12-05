"""session_paths: where a session keeps its configuration (revish-helper profile)."""
from pathlib import Path

from _helper import call, path


def appearance_config():
    return Path(call("session_paths.appearance_config"))


def session_profile(name=None):
    return path(call("session_paths.session_profile", name))


def labwc_profile():
    return session_profile("labwc")
