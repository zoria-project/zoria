#!/usr/bin/env python3
"""A window with a text field, for tests/voice.py: what stands in it goes to $TYPED after every change, every key that is not a
letter to $TYPED.keys. Its program's name is the first argument, its title the second."""
import os
import sys

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, GLib, Gtk  # noqa: E402

GLib.set_prgname(sys.argv[1])
w = Gtk.Window(title=sys.argv[2])
w.set_default_size(560, 260)
t = Gtk.TextView(wrap_mode=Gtk.WrapMode.WORD)
w.add(t)
b = t.get_buffer()


def save(_):
    with open(os.environ["TYPED"], "w") as f:
        f.write(b.get_text(b.get_start_iter(), b.get_end_iter(), True))


def key(_, e):
    if not Gdk.keyval_to_unicode(e.keyval) >= 32:
        with open(os.environ["TYPED"] + ".keys", "a") as f:
            f.write(Gdk.keyval_name(e.keyval) + "\n")


b.connect("changed", save)
w.connect("key-press-event", key)
w.connect("destroy", Gtk.main_quit)
w.show_all()
Gtk.main()
