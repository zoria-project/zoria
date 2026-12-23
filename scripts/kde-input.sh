#!/bin/sh
# kde-input.sh — read and write the user-level KDE input settings the TUNER exposes.
# Nothing here needs a password: it is all in ~/.config (kcminputrc, kxkbrc, kdeglobals)
# plus a KWin "reconfigure" so the change takes effect right away.
#
#   kde-input.sh get                 -> one JSON object with the current values
#   kde-input.sh set <key> <value>
#   kde-input.sh themes              -> installed cursor themes, one per line
#   kde-input.sh icons               -> installed icon themes, one per line
set -u

# Outside KDE these settings belong to the session itself: labwc's own file, or the generated Hyprland / Wayfire part.
# `themes` and `icons` below only list what is installed and are the same everywhere.
case "$("$(dirname "$0")/../bin/zoria-helper" profile backend 2>/dev/null)" in
    labwc) case "${1:-get}" in get|set) exec "$(dirname "$0")/../bin/zoria-helper" labwc "$@" ;; esac ;;
    hyprland|wayfire) case "${1:-get}" in get|set) exec "$(dirname "$0")/../bin/zoria-helper" input "$@" ;; esac ;;
esac
READ=""
WRITE=""
for b in kreadconfig6 kreadconfig5; do command -v "$b" >/dev/null 2>&1 && { READ="$b"; break; }; done
for b in kwriteconfig6 kwriteconfig5; do command -v "$b" >/dev/null 2>&1 && { WRITE="$b"; break; }; done

r() { # file group key default
    [ -n "$READ" ] || { printf '%s' "$4"; return; }
    v=$("$READ" --file "$1" --group "$2" --key "$3" 2>/dev/null)
    [ -n "$v" ] || v="$4"
    printf '%s' "$v"
}
w() { # file group key value
    [ -n "$WRITE" ] || return 1
    "$WRITE" --notify --file "$1" --group "$2" --key "$3" "$4"
}
qd() {
    for b in qdbus6 qdbus qdbus-qt6; do
        command -v "$b" >/dev/null 2>&1 && { "$b" "$@" >/dev/null 2>&1 && return 0; }
    done
    return 1
}
reconfigure() { qd org.kde.KWin /KWin reconfigure; }

json_escape() { printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g'; }
field() { printf '"%s": "%s"' "$1" "$(json_escape "$2")"; }

case "${1:-get}" in
get)
    numlock=$(r kcminputrc Keyboard NumLock 2)
    case "$numlock" in
        0) numlock=on ;;
        1) numlock=off ;;
        *) numlock=leave ;;
    esac
    printf '{ '
    field cursorTheme "$(r kcminputrc Mouse cursorTheme breeze_cursors)"; printf ', '
    icon_theme=$(r kdeglobals Icons Theme breeze)
    field iconTheme "$icon_theme"; printf ', '
    field iconMonochrome "$("$(dirname "$0")/../bin/zoria-helper" mono-theme "$icon_theme")"; printf ', '
    field desktops "$(r kwinrc Desktops Number 1)"; printf ', '
    field cursorSize "$(r kcminputrc Mouse cursorSize 24)"; printf ', '
    field repeatDelay "$(r kcminputrc Keyboard RepeatDelay 600)"; printf ', '
    field repeatRate "$(r kcminputrc Keyboard RepeatRate 25)"; printf ', '
    field numlock "$numlock"; printf ', '
    field doubleClick "$(r kdeglobals KDE DoubleClickInterval 400)"; printf ', '
    field layouts "$(r kxkbrc Layout LayoutList "")"; printf ', '
    field variants "$(r kxkbrc Layout VariantList "")"; printf ', '
    field switchKey "$(r kxkbrc Layout Options "")"; printf ', '
    meta=$([ -z "$READ" ] && echo plasma || "$READ" --file kwinrc --group ModifierOnlyShortcuts --key Meta --default plasma 2>/dev/null)      # empty: switched off, by the launcher or by hand
    case "$meta" in
        *zoria-launcher*|*gits-launcher*|*.launcher*) meta=shell ;;
        *.nothing*) meta=none ;;
        "") if r kglobalshortcutsrc kwin zoria-launcher "" | grep -q "^Meta,"; then meta=shell; else meta=none; fi ;;
        *) meta=plasma ;;
    esac
    field metaKey "$meta"
    printf ' }\n'
    ;;
themes)
    for d in "$HOME/.local/share/icons" "$HOME/.icons" /usr/share/icons /usr/local/share/icons; do
        [ -d "$d" ] || continue
        for t in "$d"/*; do
            [ -f "$t/cursor.theme" ] || [ -d "$t/cursors" ] || continue
            basename "$t"
        done
    done | sort -u
    ;;
icons)
    data_home=${XDG_DATA_HOME:-$HOME/.local/share}
    data_dirs=${XDG_DATA_DIRS:-/usr/local/share:/usr/share}
    scan_icons() {
        d=$1
        [ -d "$d" ] || return
        for t in "$d"/*; do
            [ -f "$t/index.theme" ] || continue
            ident=$(basename "$t")
            name=$(sed -n 's/^Name=//p' "$t/index.theme" 2>/dev/null | head -n 1)
            [ -n "$name" ] || name=$ident
            [ "$name" = "$ident" ] || name="$name [$ident]"
            printf '%s|%s\n' "$ident" "$name"
        done
    }
    {
        scan_icons "$data_home/icons"
        scan_icons "$HOME/.icons"
        old_ifs=$IFS; IFS=:
        set -- $data_dirs "$HOME/.local/share/flatpak/exports/share" /var/lib/flatpak/exports/share /run/host/usr/share
        IFS=$old_ifs
        for base in "$@"; do
            scan_icons "$base/icons"
        done
    } | sort -t '|' -k1,1 -u | sort -t '|' -k2,2f
    ;;
set)
    key="${2:-}"
    val="${3:-}"
    case "$key" in
    cursorTheme)
        w kcminputrc Mouse cursorTheme "$val"
        command -v plasma-apply-cursortheme >/dev/null 2>&1 && plasma-apply-cursortheme "$val" >/dev/null 2>&1
        reconfigure
        ;;
    cursorSize)
        w kcminputrc Mouse cursorSize "$val"
        command -v plasma-apply-cursortheme >/dev/null 2>&1 &&
            plasma-apply-cursortheme "$(r kcminputrc Mouse cursorTheme breeze_cursors)" --size "$val" >/dev/null 2>&1
        reconfigure
        ;;
    iconTheme)
        w kdeglobals Icons Theme "$val"
        qd org.kde.KIconLoader /KIconLoader reconfigure || true
        command -v dbus-send >/dev/null 2>&1 &&
            dbus-send --session --type=signal /KGlobalSettings org.kde.KGlobalSettings.notifyChange int32:0 int32:0 >/dev/null 2>&1 || true
        ;;
    desktops)
        case "$val" in *[!0-9]*|'') exit 1 ;; esac
        [ "$val" -lt 1 ] && val=1
        [ "$val" -gt 12 ] && val=12
        "$(dirname "$0")/../bin/zoria-helper" kwin-desktops "$val" || exit 1
        ;;
    repeatDelay) w kcminputrc Keyboard RepeatDelay "$val"; reconfigure ;;
    repeatRate)  w kcminputrc Keyboard RepeatRate "$val"; reconfigure ;;
    numlock)
        case "$val" in
            on) n=0 ;;
            off) n=1 ;;
            *) n=2 ;;
        esac
        w kcminputrc Keyboard NumLock "$n"
        reconfigure
        ;;
    doubleClick) w kdeglobals KDE DoubleClickInterval "$val" ;;
    metaKey)
        # KWin's "modifier only" shortcut: a D-Bus call, so our own launcher gets the same
        # harmless ping the KWin script sends (services/Hotkeys.qml listens for it)
        case "$val" in
            # Plasma 6.1+ accepts a bare modifier as a regular global shortcut.
            # Bind it directly and disable the legacy modifier-only D-Bus handler.
            shell|gits)
                m=""
                w kglobalshortcutsrc kwin zoria-launcher "Meta,Meta,ZORIA: Launcher"
                w kglobalshortcutsrc plasmashell "activate application launcher" "Alt+F1,Alt+F1,Activate Application Launcher"
                ;;
            none)
                m=""
                w kglobalshortcutsrc kwin zoria-launcher "Meta+Space,Meta+Space,ZORIA: Launcher"
                ;;
            *)
                m="org.kde.plasmashell,/PlasmaShell,org.kde.PlasmaShell,activateLauncherMenu"
                w kglobalshortcutsrc kwin zoria-launcher "Meta+Space,Meta+Space,ZORIA: Launcher"
                w kglobalshortcutsrc plasmashell "activate application launcher" "Alt+F1,Meta\\tAlt+F1,Activate Application Launcher"
                ;;
        esac
        w kwinrc ModifierOnlyShortcuts Meta "$m"
        reconfigure
        ;;
    layouts)
        w kxkbrc Layout LayoutList "$val"
        w kxkbrc Layout Use true
        w kxkbrc Layout ResetOldOptions true
        reconfigure
        ;;
    variants) w kxkbrc Layout VariantList "$val"; reconfigure ;;
    switchKey)
        [ "$val" = "none" ] && val=""
        w kxkbrc Layout Options "$val"
        w kxkbrc Layout ResetOldOptions true
        reconfigure
        ;;
    *) echo "unknown key: $key" >&2; exit 1 ;;
    esac
    echo ok
    ;;
*)
    echo "usage: kde-input.sh get | set <key> <value> | themes | icons" >&2
    exit 1
    ;;
esac
