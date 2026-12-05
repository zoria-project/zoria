#!/bin/sh
# kwin.sh — KWin virtual desktops and shortcuts over D-Bus (dbus-send is always present).
#   kwin.sh state              -> "CUR <n>" and "COUNT <n>"
#   kwin.sh switch <n>         -> switch to desktop n
#   kwin.sh shortcut <name>    -> invoke a KWin shortcut, e.g. "Overview", "Show Desktop"
if [ "${REVISH_COMPOSITOR:-}" = labwc ]; then
    case "$1" in
        state|switch) exec "$(dirname "$0")/../bin/revish-workspaces" "$@" ;;
        *) exit 0 ;;
    esac
fi
case "${REVISH_COMPOSITOR:-}" in
    wayfire)
        case "$1" in state|switch) exec "$(dirname "$0")/../bin/revish-helper" wf "$@" ;; *) exit 0 ;; esac ;;
    hyprland)
        case "$1" in
            state) cur=$(hyprctl activeworkspace -j 2>/dev/null | sed -n 's/^[[:space:]]*"id":[[:space:]]*\(-\{0,1\}[0-9][0-9]*\).*/\1/p' | head -n 1)
                   echo "CUR ${cur:-1}"
                   echo "COUNT ${REVISH_WORKSPACES:-$(cat "${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}/revish/places" 2>/dev/null || echo 4)}" ;;
            switch) case "${2:-}" in ''|*[!0-9]*) exit 1 ;; esac
                    "$(dirname "$0")/hypr-dispatch.sh" "hl.dsp.focus({ workspace = $2 })" workspace "$2" ;;
        esac
        exit 0 ;;
esac
case "$1" in
state)
    cur=$(dbus-send --session --print-reply --dest=org.kde.KWin /KWin org.kde.KWin.currentDesktop 2>/dev/null | awk '/int32/{print $2}')
    cnt=$(dbus-send --session --print-reply --dest=org.kde.KWin /VirtualDesktopManager \
          org.freedesktop.DBus.Properties.Get string:org.kde.KWin.VirtualDesktopManager string:count 2>/dev/null | awk '/uint32/{print $NF}')
    echo "CUR ${cur:-1}"
    echo "COUNT ${cnt:-1}"
    ;;
switch)
    dbus-send --session --type=method_call --dest=org.kde.kglobalaccel /component/kwin \
        org.kde.kglobalaccel.Component.invokeShortcut "string:Switch to Desktop $2"
    ;;
shortcut)
    shift
    dbus-send --session --type=method_call --dest=org.kde.kglobalaccel /component/kwin \
        org.kde.kglobalaccel.Component.invokeShortcut "string:$*"
    ;;
esac
