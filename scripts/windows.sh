#!/bin/sh
# windows.sh — KWin window list through kdotool (KWin exposes no wlr-foreign-toplevel).
# Every kdotool call injects a temporary KWin script, so this is kept to
# two calls per refresh; window classes are fetched once per new window and cached.
#
#   windows.sh list             -> "ACTIVE <id>" + "WIN <id>" per window, or "NOKDOTOOL"
#   windows.sh list-desktop     -> same, only windows on the current virtual desktop
#   windows.sh class <id>...    -> "<id><TAB><class>" per id
#   windows.sh titles <id>...   -> "<id><TAB><title>" per id
#   windows.sh active-geom      -> kdotool geometry block of the focused window
#   windows.sh title-geom <title> / title-move <title> <x> <y>
#   windows.sh activate|minimize|close <id>
#   windows.sh focus-app <name>...  -> activate the first window whose class matches a name (case-insensitive)
command -v kdotool >/dev/null 2>&1 || { echo "NOKDOTOOL"; exit 0; }

case "$1" in
list|list-desktop)
    echo "ACTIVE $(kdotool getactivewindow 2>/dev/null)"
    if [ "$1" = list-desktop ]; then
        # current desktop as kdotool numbers it, so --desktop gets the same base
        cur=$(kdotool get_desktop 2>/dev/null)
        out=""
        [ -n "$cur" ] && out=$(kdotool search --desktop "$cur" --class . 2>/dev/null)
        # empty result although the focused window sits on this desktop = numbering mismatch -> fall back
        if [ -z "$out" ] && act=$(kdotool getactivewindow 2>/dev/null) && [ -n "$act" ] \
            && [ "$(kdotool get_desktop_for_window "$act" 2>/dev/null)" = "$cur" ]; then
            cur=""
        fi
        if [ -n "$cur" ]; then
            echo "SCOPE desktop $cur"
            printf '%s\n' "$out" | while read -r id; do [ -n "$id" ] && echo "WIN $id"; done
            exit 0
        fi
    fi
    echo "SCOPE global"
    kdotool search --class . 2>/dev/null | while read -r id; do
        [ -n "$id" ] && echo "WIN $id"
    done
    ;;
class)
    shift
    for id in "$@"; do printf '%s\t%s\n' "$id" "$(kdotool getwindowclassname "$id" 2>/dev/null)"; done
    ;;
titles)
    shift
    for id in "$@"; do printf '%s\t%s\n' "$id" "$(kdotool getwindowname "$id" 2>/dev/null | tr '\t\n' '  ')"; done
    ;;
active-geom) kdotool getactivewindow getwindowgeometry 2>/dev/null ;;
title-geom)
    id=$(kdotool search -l 1 --title "$2" 2>/dev/null | head -n 1)
    [ -n "$id" ] && kdotool getwindowgeometry "$id" 2>/dev/null
    ;;
title-move)
    id=$(kdotool search -l 1 --title "$2" 2>/dev/null | head -n 1)
    [ -n "$id" ] && kdotool windowmove "$id" "$3" "$4" 2>/dev/null
    ;;
activate) kdotool windowactivate "$2" ;;
focus-app)
    shift
    for n in "$@"; do
        [ -n "$n" ] || continue
        # case-insensitive regex without flags: "vesktop" -> "[vV][eE]..."; dots become [.]
        pat=$(printf '%s' "$n" | awk '{ o=""; for (i=1;i<=length($0);i++) { c=substr($0,i,1); u=toupper(c); l=tolower(c); if (c==".") o = o "[.]"; else o = o ((u!=l) ? "[" l u "]" : c) } print o }')
        id=$(kdotool search --class "^${pat}$" 2>/dev/null | head -n 1)
        [ -z "$id" ] && id=$(kdotool search --class "${pat}" 2>/dev/null | head -n 1)
        if [ -n "$id" ]; then kdotool windowactivate "$id"; echo "FOCUSED $id"; exit 0; fi
    done
    echo "NOTFOUND"
    ;;
minimize) kdotool windowminimize "$2" ;;
close)    kdotool windowclose "$2" ;;
esac
