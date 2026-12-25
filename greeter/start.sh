#!/bin/sh
# start.sh — what greetd runs, as its greeter user: a labwc of the greeter's own (greeter/labwc: no keys, no menus) with
# the greeter inside. labwc ends with the greeter (-S), and greetd then starts the session that was asked for.
#   /etc/greetd/config.toml:  [default_session]  command = "zoria-greeter"  (or this file's path)  user = "greeter"
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
# the machine's keyboard layout (localectl writes it here), so a password is typed the way it was set
kb=/etc/X11/xorg.conf.d/00-keyboard.conf
if [ -z "${XKB_DEFAULT_LAYOUT:-}" ] && [ -r "$kb" ]; then
    XKB_DEFAULT_LAYOUT=$(sed -n 's/.*"XkbLayout"[[:space:]]*"\([^"]*\)".*/\1/p' "$kb" | head -n 1)
    XKB_DEFAULT_VARIANT=$(sed -n 's/.*"XkbVariant"[[:space:]]*"\([^"]*\)".*/\1/p' "$kb" | head -n 1)
    export XKB_DEFAULT_LAYOUT XKB_DEFAULT_VARIANT
fi
# without systemd that file may be missing: the console's own keymap (OpenRC: "pl", "de-latin1") names the layout too
if [ -z "${XKB_DEFAULT_LAYOUT:-}" ] && [ -r /etc/conf.d/keymaps ]; then
    XKB_DEFAULT_LAYOUT=$(sed -n 's/^[[:space:]]*keymap="\{0,1\}\([a-z][a-z]\)\([^A-Za-z].*\)\{0,1\}$/\1/p' /etc/conf.d/keymaps | tail -n 1)
    [ -n "$XKB_DEFAULT_LAYOUT" ] && export XKB_DEFAULT_LAYOUT || unset XKB_DEFAULT_LAYOUT
fi
# what the greeter remembers (the last user and session): the package makes this folder the greeter user's
[ -z "${XDG_STATE_HOME:-}" ] && [ -w /var/lib/zoria-greeter ] && export XDG_STATE_HOME=/var/lib/zoria-greeter
exec labwc -C "$here/labwc" -S "$here/run.sh"
