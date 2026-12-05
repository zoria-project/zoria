"""terminal_include: foot's and kitty's include line (revish-helper terminal include)."""
from _helper import call


def update(kind, text, palette):
    return call("terminal.include_update", kind, text, str(palette))
