#!/bin/sh
# kwin.sh — KWin virtual desktops and shortcuts over D-Bus (dbus-send is always present).
#   kwin.sh state              -> "CUR <n>" and "COUNT <n>"
#   kwin.sh switch <n>         -> switch to desktop n
#   kwin.sh shortcut <name>    -> invoke a KWin shortcut, e.g. "Overview", "Show Desktop"
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
if [ "${ZORIA_COMPOSITOR:-}" = labwc ]; then
    case "$1" in
        state|switch) exec "$(dirname "$0")/../bin/zoria-workspaces" "$@" ;;
        *) exit 0 ;;
    esac
fi
case "${ZORIA_COMPOSITOR:-}" in
    wayfire)
        case "$1" in state|switch) exec "$(dirname "$0")/../bin/zoria-helper" wf "$@" ;; *) exit 0 ;; esac ;;
    hyprland)
        case "$1" in
            state) cur=$(hyprctl activeworkspace -j 2>/dev/null | sed -n 's/^[[:space:]]*"id":[[:space:]]*\(-\{0,1\}[0-9][0-9]*\).*/\1/p' | head -n 1)
                   echo "CUR ${cur:-1}"
                   echo "COUNT ${ZORIA_WORKSPACES:-$(cat "${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}/zoria/places" 2>/dev/null || echo 4)}" ;;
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
