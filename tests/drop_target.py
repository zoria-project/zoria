#!/usr/bin/env python3
"""A window that takes dropped files, for tests/launcher_drag.py: writes the raw text/uri-list to $DROP_LOG. GTK, because a Qt
program asks the documents portal first, and a private session has none."""
import os

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, Gtk  # noqa: E402


def say(text):
    with open(os.environ["DROP_LOG"], "a") as f:
        f.write(text + "\n")


w = Gtk.Window(title="Chat")
w.set_default_size(460, 300)
box = Gtk.EventBox()
box.add(Gtk.Label(label="drop here"))
w.add(box)
box.drag_dest_set(Gtk.DestDefaults.ALL, [Gtk.TargetEntry.new("text/uri-list", 0, 0)], Gdk.DragAction.COPY)
box.connect("drag-data-received", lambda _w, ctx, _x, _y, data, _i, _t: say("dropped " + data.get_data().decode().strip() + " " + ctx.get_selected_action().value_nicks[0]))
w.connect("destroy", Gtk.main_quit)
w.show_all()
Gtk.main()
