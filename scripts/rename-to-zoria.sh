#!/bin/sh
# rename-to-zoria.sh — what the shell left on this computer under its earlier names (ReviSH: revish; ZAIAC: zaiac) takes
# the name ZORIA (ROADMAP 75, stage 3). It moves, never copies or deletes:
#   * each folder of the shell (~/.config/revish, ~/.local/state/revish, ~/.local/share/revish, ~/.cache/revish,
#     ~/.config/revish-extras, the same under zaiac, and that folder inside each private profile) moves to its zoria
#     name, and a link with the old name stays, so whatever still names the old path (a session started before, a
#     generated file, a lock screen) keeps working; a link with an old name that pointed to the other old name is
#     pointed at zoria;
#   * the marked parts in your Hyprland, Wayfire, GTK and Firefox files (">>> revish" or ">>> zaiac" … "<<< …") are
#     marked zoria, so the next apply replaces them instead of adding a second part; each file is copied into the
#     backup first;
#   * the menu entries, icons, Nemo actions, fish files and KDE colour schemes the shell wrote under the old names go
#     into the backup folder (the next setup writes them under the new one), so nothing shows twice.
# Run again, it does only what is left. The session start runs it (scripts/session.sh, scripts/labwc-session.sh), and
# so does zoria-setup. Root's part (a pacman hook under an old name) is only printed.
#   sh scripts/rename-to-zoria.sh              the above
#   sh scripts/rename-to-zoria.sh --checkout   also the checkout ~/.config/quickshell/revish (or zaiac) -> zoria
#                                              (no shell may run from it)
set -u
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_*; never read in a test, and a folder
# only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "$HOME"|"$HOME"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
[ -n "${ZORIA_BASE_STATE_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_STATE_HOME:-}" "${ZAIAC_BASE_STATE_HOME:-}"; do case "$_w" in "$HOME"|"$HOME"/*) ZORIA_BASE_STATE_HOME=$_w; break ;; esac; done
CFG=${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}
STATE=${ZORIA_BASE_STATE_HOME:-${XDG_STATE_HOME:-$HOME/.local/state}}
DATA=${XDG_DATA_HOME:-$HOME/.local/share}
CACHE=${XDG_CACHE_HOME:-$HOME/.cache}
OLD="zaiac revish"                 # zaiac first: where both are, revish was the link to zaiac (ZAIAC's own migration)
stamp=$(date +%Y%m%d-%H%M%S)
backup="$CFG/zoria/migration-backups/rename-zoria-$stamp"     # made when the first thing goes into it
said=""

say() { [ -n "$said" ] || { echo "== ZORIA: the earlier names' files on this computer"; said=1; }; echo "   $*"; }
# the backup folder (called as $(keep): it makes the folder and says where it is)
keep() {
    mkdir -p "$backup" || exit 1
    echo "$backup"
}

# OLD moves to NEW and a link OLD -> NEW stays. NEW there already (a build or the other old name made it first): what
# OLD holds that NEW does not moves in, then the link; a name in both stays where it is, said, and so does OLD
move() {
    old=$1 new=$2
    [ -d "$old" ] && [ ! -L "$old" ] || return 0
    if [ -L "$new" ] || { [ -e "$new" ] && [ ! -d "$new" ]; }; then
        say "!! left as it is: $old ($new is not a folder)"
        return 0
    fi
    if [ ! -e "$new" ]; then
        mv "$old" "$new" && ln -s "${new##*/}" "$old" && say "moved: $old -> $new (a link stays)"
        return 0
    fi
    both=""
    for e in "$old"/* "$old"/.[!.]* "$old"/..?*; do
        [ -e "$e" ] || [ -L "$e" ] || continue
        n=${e##*/}
        if [ -e "$new/$n" ] || [ -L "$new/$n" ]; then both="$both $n"; else mv "$e" "$new/$n"; fi
    done
    if [ -z "$both" ] && rmdir "$old" 2>/dev/null; then
        ln -s "${new##*/}" "$old" && say "moved into $new: $old (a link stays)"
    else
        say "!! in both $old and $new, left as they are:$both"
    fi
}
# a link OLD that leads to NEW through the other old name points at NEW itself (one link fewer on the way)
relink() {
    old=$1 new=$2
    [ -L "$old" ] && [ -d "$new" ] && [ ! -L "$new" ] || return 0
    [ "$(readlink "$old")" = "${new##*/}" ] && return 0
    a=$(cd -P -- "$old" 2>/dev/null && pwd) b=$(cd -P -- "$new" && pwd)
    [ -n "$a" ] && [ "$a" = "$b" ] || return 0
    ln -sfn "${new##*/}" "$old" && say "link: $old -> ${new##*/}"
}

checkout=0
[ "${1:-}" = --checkout ] && checkout=1

# 1. the folders, the shell's own first, then the old folder inside each private profile
for o in $OLD; do
    move "$CFG/$o" "$CFG/zoria"
    move "$STATE/$o" "$STATE/zoria"
    move "$DATA/$o" "$DATA/zoria"
    move "$CACHE/$o" "$CACHE/zoria"
    move "$CFG/$o-extras" "$CFG/zoria-extras"
done
for o in $OLD; do
    for d in "$CFG" "$STATE" "$DATA" "$CACHE"; do relink "$d/$o" "$d/zoria"; done
    relink "$CFG/$o-extras" "$CFG/zoria-extras"
done
for p in "$CFG"/zoria/profiles/* "$STATE"/zoria/*; do
    [ -d "$p" ] && [ ! -L "$p" ] || continue
    for o in $OLD; do move "$p/$o" "$p/zoria"; done
    for o in $OLD; do relink "$p/$o" "$p/zoria"; done
done

# 1b. the shell's own saved state (settings.json, the pins, panels.json …). Quickshell keeps it under an id, and until
# 2026-12-18 that id was the md5 of the path to shell.qml: a checkout moved or renamed started with no settings (that
# is how INDEX's pin went on 2026-12-10, ROADMAP 189). shell.qml names its id now (zoria); the newest state of a path
# the shell ran from moves there, a link with the old id stays.
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." 2>/dev/null && pwd)
ids=""
for p in "$here" "$CFG/quickshell/revish" "$CFG/quickshell/zaiac" "$CFG/quickshell/re-v1" "$CFG/quickshell/gits-unix" \
         /usr/share/revish /usr/share/zaiac "$HOME/Documents/revish" "$HOME/Projects/revish" "$HOME/Projects/zaiac"; do
    [ -n "$p" ] && ids="$ids $(printf '%s' "$p/shell.qml" | md5sum | cut -c1-32)"
done
# A zoria folder the shell made before this ran (it was restarted with the new shell.qml in a session started before)
# holds only defaults: it goes into the backup, once; .earlier-id in the folder says it was done.
for s in "$STATE"/quickshell/by-shell "$STATE"/zoria/*/quickshell/by-shell; do
    [ -d "$s" ] && [ ! -L "$s/zoria" ] && [ ! -e "$s/zoria/.earlier-id" ] || continue
    best=""
    for id in $ids; do
        [ -f "$s/$id/settings.json" ] && [ ! -L "$s/$id" ] || continue
        if [ -z "$best" ] || [ "$s/$id/settings.json" -nt "$s/$best/settings.json" ]; then best=$id; fi
    done
    [ -n "$best" ] || continue
    if [ -e "$s/zoria" ]; then
        b=$(keep)/aside${s#"$HOME"}
        mkdir -p "$b" && mv "$s/zoria" "$b/zoria" && say "put aside (made before the settings moved): $s/zoria" || continue
    fi
    mv "$s/$best" "$s/zoria" && ln -s zoria "$s/$best" && printf '%s\n' "$best" > "$s/zoria/.earlier-id" \
        && say "the shell's settings: $s/$best -> zoria (a link stays)"
done

# 2. the marked parts: the begin and end lines only
for f in "$CFG/hypr/hyprland.lua" "$CFG/hypr/hyprland.conf" "$CFG/wayfire.ini" "$CFG/gtk-3.0/gtk.css" "$CFG/gtk-4.0/gtk.css" \
         "$CFG"/zoria/profiles/*/gtk-3.0/gtk.css "$CFG"/zoria/profiles/*/gtk-4.0/gtk.css \
         "$HOME"/.mozilla/firefox/*/chrome/userChrome.css "$HOME"/.mozilla/firefox/*/chrome/userContent.css; do
    [ -f "$f" ] && [ ! -L "$f" ] || continue
    grep -Eq '(>>>|<<<) (revish|zaiac)' "$f" || continue
    b=$(keep)/marked${f#"$HOME"}
    mkdir -p "${b%/*}" && cp -p "$f" "$b" || continue
    tmp="$f.zoria-$$"
    sed -E 's/(>>>|<<<) (revish|zaiac)/\1 zoria/' "$f" > "$tmp" && cat "$tmp" > "$f" && rm -f "$tmp" && say "re-marked: $f"
done

# 3. what the shell wrote elsewhere under the old names; only what is recognisably its own
aside() {     # FILE: into the backup, its path kept
    b=$(keep)/aside${1#"$HOME"}
    mkdir -p "${b%/*}" && mv "$1" "$b" && say "put aside: $1"
}
for o in $OLD; do
    for f in "$DATA"/applications/"$o"-*.desktop; do
        [ -f "$f" ] && grep -q '/scripts/' "$f" && aside "$f"
    done
    for f in "$DATA"/icons/hicolor/scalable/apps/"$o".svg "$DATA"/icons/hicolor/scalable/apps/"$o"-*.svg \
             "$DATA"/icons/hicolor/32x32/apps/"$o"-*.png; do
        [ -f "$f" ] && aside "$f"
    done
    for f in "$DATA"/nemo/actions/"$o"-*.nemo_action; do
        [ -f "$f" ] && grep -q '/scripts/' "$f" && aside "$f"
    done
    for d in "$CFG/fish/conf.d" "$CFG"/zoria/profiles/*/fish/conf.d; do
        for f in "$d/$o-profile.fish" "$d/$o-colors.fish" "$d/$o-refresh.fish"; do
            [ -f "$f" ] && aside "$f"
        done
    done
done
# 3b. web apps made under an earlier name (zoria-helper webapp): the entry takes the zoria name, so the shell lists and
# removes it again; its icons move (a link stays); the browser profile moved with the data folder in 1
for o in $OLD; do
    move "$DATA/icons/$o-webapps" "$DATA/icons/zoria-webapps"
    for f in "$DATA"/applications/"$o"-webapp-*.desktop; do
        [ -f "$f" ] && grep -q '^X-[A-Za-z]*-WebApp=' "$f" || continue
        n="$DATA/applications/zoria-webapp-${f##*/"$o"-webapp-}"
        if [ -e "$n" ]; then aside "$f"; continue; fi
        b=$(keep)/aside${f#"$HOME"}
        mkdir -p "${b%/*}" && mv "$f" "$b" || continue
        sed -e "s|/$o/webapps/|/zoria/webapps/|g" -e "s|/icons/$o-webapps/|/icons/zoria-webapps/|g" \
            -e 's|^X-[A-Za-z]*-WebApp=|X-ZORIA-WebApp=|' "$b" > "$n" && say "web app: ${f##*/} -> ${n##*/}"
    done
done
for f in "$DATA"/color-schemes/ReviSH\ *.colors "$DATA"/color-schemes/ZAIAC\ *.colors "$DATA"/color-schemes/ReviSH-Live.colors \
         "$DATA"/color-schemes/ZAIAC-Live.colors; do     # the live scheme KDE's applications follow is ZORIA-Live now
    [ -f "$f" ] && aside "$f"
done
if [ -n "$said" ] && [ -d "$backup" ]; then say "backup: $backup"; fi

# 4. root's part, printed only (when the rest was done now)
if [ -n "$said" ]; then     # said once, with the rest
    for o in $OLD; do
        h=/etc/pacman.d/hooks/$o-hyprland-plugins.hook
        [ -f "$h" ] || continue
        say "a pacman hook still has an old name (setup writes zoria-hyprland-plugins.hook); as root:"
        say "  sudo mv $h $h.old"
    done
fi

# 5. the checkout, only when asked and when no shell runs from it
if [ "$checkout" = 1 ]; then
    new="$CFG/quickshell/zoria"
    for o in $OLD; do
        old="$CFG/quickshell/$o"
        [ -d "$old" ] && [ ! -L "$old" ] || continue
        running=0
        for p in /proc/[0-9]*; do
            [ "$p" = "/proc/$$" ] || [ "$p" = "/proc/$PPID" ] && continue
            { tr '\0' ' ' < "$p/cmdline"; readlink "$p/cwd"; } 2>/dev/null | grep -qF "$old" && { running=1; break; }
        done
        if [ "$running" = 1 ]; then
            echo "!! something runs from $old (the shell?): log out first, or stop it, then run again with --checkout" >&2
            exit 1
        fi
        move "$old" "$new"
    done
    for o in $OLD; do relink "$CFG/quickshell/$o" "$new"; done
fi
exit 0
