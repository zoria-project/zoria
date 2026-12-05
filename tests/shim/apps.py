"""apps: Zed (revish-helper)."""
from _helper import call, path


def set_zed_theme(text):
    return call("apps.set_zed_theme", text)


def zed_apply(sc, look_home, real_home):
    return path(call("apps.zed_apply", sc, str(look_home), str(real_home)))


def contrast(a, b):
    return call("apps.contrast", a, b)
