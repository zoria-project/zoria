"""alacritty_import: Alacritty's import list (zoria-helper terminal alacritty-import)."""
from _helper import call


def update(text, palette_path):
    return call("terminal.alacritty_update", text, str(palette_path))
