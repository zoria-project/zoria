"""toolkit: GTK, Qt and KDE colours (revish-helper)."""
from pathlib import Path

import tokens as _tokens
from _helper import call

BEGIN = call("toolkit.BEGIN")


def gtk_css(name, sc):
    return call("toolkit.gtk_css", name, sc)


def qt6ct_palette(sc):
    return call("toolkit.qt6ct_palette", sc)


def kde_scheme(name, sc):
    return call("toolkit.kde_scheme", name, sc)


def resolve(preset, phosphor=None, appearance=None):
    return tuple(call("toolkit.resolve", preset, phosphor, appearance, _tokens.PALETTE))


def apply(preset, config_home, data_home=None, phosphor=None, appearance=None, kde=True):
    return [Path(p) for p in call("toolkit.apply", preset, str(config_home), str(data_home) if data_home else None, phosphor, appearance, kde,
                                  _tokens.PALETTE)]
