"""desktop_settings: which desktop this is and the idle policy (revish-helper)."""
from _helper import call


def backend(environ=None):
    import os
    return call("session_paths.backend", env=dict(os.environ if environ is None else environ))


def idle_policy(settings, on_battery=False, low_battery=False):
    return call("desktop_settings.idle_policy", settings, on_battery, low_battery)
