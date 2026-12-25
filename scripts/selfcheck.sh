#!/bin/sh
# selfcheck.sh — one command that collects everything needed to debug this shell.
# Writes a plain-text report to ~/.local/state/zoria/diag.txt and prints where it landed.
# Reads only; changes nothing.
# Detects the active backend (labwc or KWin/Plasma) and only runs the checks
# that apply to it, so the report never reports irrelevant tools as missing.
set -u

# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
HERE=$(cd "$(dirname "$0")/.." && pwd)
STATE="${XDG_STATE_HOME:-$HOME/.local/state}/zoria"            # outside the checkout, which may be read-only (/usr/share/zoria)
mkdir -p "$STATE"
OUT="$STATE/diag.txt"
exec 3>&1                     # the terminal (or whoever called): the report is shown there too when it is done
exec >"$OUT" 2>&1

line() { printf '\n===== %s =====\n' "$1"; }
have() { command -v "$1" >/dev/null 2>&1; }
report_tool() {
    if have "$1"; then printf '%-28s yes\n' "$1"; else printf '%-28s NO\n' "$1"; fi
}

# --- backend detection -------------------------------------------------
# Same test as services/Compositor.qml: explicit env var wins, then
# XDG_CURRENT_DESKTOP. Falls back to "kwin" so an unset/odd session still
# gets a full report instead of an empty one.
BACKEND=$("$HERE/bin/zoria-helper" profile backend) || exit 1

line "when"
date
echo "config dir: $HERE"
echo "backend: $BACKEND (ZORIA_COMPOSITOR=${ZORIA_COMPOSITOR:-unset}, XDG_CURRENT_DESKTOP=${XDG_CURRENT_DESKTOP:-unset})"
echo "session: ${XDG_SESSION_TYPE:-?} / WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-?}"
echo "config profile: ${XDG_CONFIG_HOME:-$HOME/.config}"
echo "base config: ${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
echo "state profile: ${XDG_STATE_HOME:-$HOME/.local/state}"
[ -e "$HOME/.config/zoria/labwc-migrated" ] && echo "labwc-migrated marker: present ($HOME/.config/zoria/labwc-migrated)"

line "versions"
qs --version 2>/dev/null || echo "qs: NOT FOUND"
if [ "$BACKEND" = "labwc" ]; then
    labwc --version 2>/dev/null || echo "labwc: NOT FOUND"
elif [ "$BACKEND" = "hyprland" ]; then
    hyprctl version 2>/dev/null | head -n 2 || echo "Hyprland: NOT FOUND (needs 0.52.1 or newer)"
elif [ "$BACKEND" = "wayfire" ]; then
    wayfire --version 2>/dev/null || echo "wayfire: NOT FOUND (needs 0.11 or newer)"
else
    plasmashell --version 2>/dev/null
    kwin_wayland --version 2>/dev/null
fi

line "tools the shell calls (common)"
for t in wl-copy wl-paste cliphist notify-send git shuf flock; do
    report_tool "$t"
done

if [ "$BACKEND" = "hyprland" ] || [ "$BACKEND" = "wayfire" ]; then
    # C8: list what is missing together with the one command that fixes it (Arch package names).
    line "desktop contract ($BACKEND)"
    need() { # tool package
        if have "$1"; then printf '%-28s yes\n' "$1"; else printf '%-28s NO   fix: sudo pacman -S %s\n' "$1" "$2"; fi
    }
    if [ "$BACKEND" = "hyprland" ]; then
        need Hyprland hyprland; need hyprctl hyprland; need hypridle hypridle; need hyprsunset hyprsunset
    else
        need wayfire wayfire; need wlsunset wlsunset; need swayidle swayidle
    fi
    need hyprlock hyprlock; need grim grim; need slurp slurp; need wl-copy wl-clipboard; need cliphist cliphist
    need gpu-screen-recorder gpu-screen-recorder; need qt6ct qt6ct; need alacritty alacritty
    need gnome-keyring-daemon gnome-keyring; need upower upower; need powerprofilesctl power-profiles-daemon
    for agent in /usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1 /usr/lib/polkit-kde-authentication-agent-1; do
        if [ -x "$agent" ]; then echo "polkit agent found: $agent"; fi
    done
    if [ "$BACKEND" = "wayfire" ]; then
        ls /usr/lib/wayfire/libsession-lock.so >/dev/null 2>&1 && echo "session-lock plugin: present" || echo "session-lock plugin: MISSING (lock screen needs it)"
        [ -n "${WAYFIRE_SOCKET:-}" ] && echo "WAYFIRE_SOCKET: $WAYFIRE_SOCKET" || echo "WAYFIRE_SOCKET: unset (workspaces need it)"
    fi
    echo "generated config:"
    ls -l "${ZORIA_BASE_CONFIG_HOME:-$HOME/.config}/hypr/zoria.conf" 2>/dev/null || true
    grep -c '>>> zoria' "${ZORIA_BASE_CONFIG_HOME:-$HOME/.config}/wayfire.ini" 2>/dev/null | sed 's/^/wayfire.ini ZORIA blocks: /' || true
    line "one of each (C1)"
    for p in "Qs (ZORIA)" qs swayidle hypridle hyprlock; do printf '%-12s %s\n' "$p" "$(pgrep -cx "$p" 2>/dev/null || echo 0)"; done
fi
if [ "$BACKEND" = "labwc" ]; then
    line "tools the shell calls (labwc)"
    for t in labwc wlr-randr grim slurp swayidle hyprlock gammastep wf-recorder \
             gpu-screen-recorder ffmpeg yt-dlp mpv kdotool qt6ct gnome-keyring-daemon \
             dbus-update-activation-environment; do
        report_tool "$t"
    done
    for agent in /usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1 \
                 /usr/lib/polkit-kde-authentication-agent-1; do
        if [ -x "$agent" ]; then echo "polkit agent found: $agent"; fi
    done
    if [ ! -x "$HERE/bin/zoria-workspaces" ]; then
        echo "bin/zoria-workspaces: NOT BUILT (run scripts/build-labwc-tools.sh)"
    elif [ "$HERE/integrations/labwc/workspaces.c" -nt "$HERE/bin/zoria-workspaces" ]; then
        echo "bin/zoria-workspaces: OLDER THAN ITS SOURCE (the next labwc session rebuilds it; or run scripts/build-labwc-tools.sh)"
    else
        echo "bin/zoria-workspaces: built"
        pgrep -af "zoria-workspaces watch" >/dev/null && echo "  watching the workspaces for the shell" \
            || echo "  not watching (outside labwc, or the shell is not running)"
    fi
    if [ ! -x "$HERE/bin/zoria-helper" ]; then
        echo "bin/zoria-helper: NOT BUILT (run scripts/build-helper.sh; the next session start builds it)"
    elif [ -n "$(find "$HERE/tools/helper" -newer "$HERE/bin/zoria-helper" -name '*.?pp' | head -n 1)" ]; then
        echo "bin/zoria-helper: OLDER THAN ITS SOURCE (the next session start rebuilds it; or run scripts/build-helper.sh)"
    else
        echo "bin/zoria-helper: built"
    fi
    line "ssh agent (gcr-ssh-agent; gnome-keyring 50+ has no ssh component)"
    if [ ! -d /run/systemd/system ]; then
        pgrep -u "$(id -u)" -x gcr-ssh-agent >/dev/null && echo "gcr-ssh-agent: running" || echo "gcr-ssh-agent: not running (the session starts it when gcr is installed)"
    elif systemctl --user is-active gcr-ssh-agent.socket >/dev/null 2>&1; then
        echo "gcr-ssh-agent.socket: active"
        [ -n "${SSH_AUTH_SOCK:-}" ] && echo "SSH_AUTH_SOCK: $SSH_AUTH_SOCK" || echo "SSH_AUTH_SOCK: unset in this shell"
    else
        echo "gcr-ssh-agent.socket: NOT active (run: systemctl --user enable --now gcr-ssh-agent.socket)"
    fi
elif [ "$BACKEND" != "hyprland" ] && [ "$BACKEND" != "wayfire" ]; then
    line "tools the shell calls (KWin/Plasma)"
    for t in spectacle gpu-screen-recorder ffmpeg yt-dlp mpv alacritty kdotool tmux cava \
             kwriteconfig6 kreadconfig6 qdbus6 qdbus plasma-apply-colorscheme \
             plasma-apply-wallpaperimage; do
        report_tool "$t"
    done
fi
for app in helper imaging dragnet music; do                  # ZORIA's own programs (scripts/build-*.sh)
    if [ -x "$HERE/bin/zoria-$app" ]; then printf '%-28s yes\n' "zoria-$app"; else printf '%-28s NOT BUILT\n' "zoria-$app"; fi
done

line "is the shell running"
pgrep -af "Qs \(ZORIA\)" || pgrep -af "qs .*zoria" || pgrep -af "qs -p" || pgrep -af quickshell || echo "not running?"

if [ "$BACKEND" = "labwc" ]; then
    line "is labwc running"
    pgrep -ax labwc || echo "not running?"
    line "session helpers"
    pgrep -af swayidle || echo "swayidle: not running"
    pgrep -af hyprlock || echo "hyprlock: not running (expected unless locked)"
    pgrep -af polkit-.*-authentication-agent || echo "polkit agent: not running"
    [ ! -d /run/systemd/system ] || systemctl --user is-active labwc-session.target 2>/dev/null |
        sed 's/^/labwc-session.target: /'
elif [ "$BACKEND" = "hyprland" ] || [ "$BACKEND" = "wayfire" ]; then
    line "is $BACKEND running"
    pgrep -ax "$( [ "$BACKEND" = hyprland ] && echo Hyprland || echo wayfire )" || echo "not running?"
else
    line "is KWin running"
    pgrep -ax kwin_wayland || echo "not running?"
fi

line "quickshell log (last 200 lines)"
qs -p "$HERE" log 2>/dev/null | tail -n 200 ||
    for f in /run/user/$(id -u)/quickshell/by-id/*/log.qslog; do
        [ -e "$f" ] || continue
        echo "--- $f"
        qs log -p "$f" 2>/dev/null | tail -n 200 || echo "(cannot read this format)"
    done

line "state files"
for d in "${XDG_STATE_HOME:-$HOME/.local/state}"/quickshell/by-shell/*; do
    [ -d "$d" ] || continue
    echo "--- $d"
    ls -l "$d"
    for j in settings.json shortcuts.json theme.json wallpaper.json usage.json panels.json; do
        [ -f "$d/$j" ] || continue
        echo "----- $j"
        head -c 4000 "$d/$j"
        echo
    done
done

if [ "$BACKEND" = "labwc" ]; then
    line "labwc native settings"
    F="$HOME/.config/zoria/labwc.json"
    if [ -f "$F" ]; then echo "--- $F"; head -c 4000 "$F"; echo; else echo "not present: $F"; fi
    line "generated labwc config"
    if [ -d "$HOME/.config/labwc" ]; then
        ls -la "$HOME/.config/labwc"
    else
        echo "no ~/.config/labwc — install with bin/zoria-helper labwc install"
    fi
    line "outputs (wlr-randr)"
    wlr-randr 2>&1 || echo "wlr-randr not available"
    line "night light (gammastep)"
    P="${XDG_STATE_HOME:-$HOME/.local/state}/zoria/gammastep.pid"
    if [ -f "$P" ]; then
        pid=$(cat "$P")
        if [ -e "/proc/$pid/comm" ]; then echo "gammastep running, pid $pid"; else echo "stale pid file: $P"; fi
    else
        echo "gammastep: off (no pid file)"
    fi
else
    line "generated KWin user shortcuts"
    P="$HOME/.local/share/kwin/scripts/zoria-user"
    if [ -d "$P" ]; then
        find "$P" -type f -exec echo "--- {}" \; -exec cat {} \;
    else
        echo "not generated (no shortcut of your own yet?)"
    fi
    kreadconfig6 --file kwinrc --group Plugins --key zoria-userEnabled 2>/dev/null |
        sed 's/^/kwinrc Plugins zoria-userEnabled = /'

    line "kwinrc keys this shell touches"
    for k in "Plugins blurEnabled" "Plugins contrastEnabled" "KDE AnimationDurationFactor" \
             "ModifierOnlyShortcuts Meta"; do
        g=${k% *}; n=${k#* }
        printf '%-38s %s\n' "$k" "$(kreadconfig6 --file kwinrc --group "$g" --key "$n" 2>/dev/null)"
    done
fi

line "wallpaper + theme"
sh "$HERE/scripts/wallpaper.sh" plugin 2>&1 | sed 's/^/active plugin: /'
sh "$HERE/scripts/wallpaper.sh" current 2>&1 | sed 's/^/current image: /'
if [ "$BACKEND" = "labwc" ]; then
    # No KDE colour scheme to read on labwc; --kde would silently read stale
    # kdeglobals left over from the old session, so use --wallpaper instead.
    "$HERE/bin/zoria-helper" palette --wallpaper >/dev/null 2>&1 && echo "palette --wallpaper: ok" || echo "palette --wallpaper: FAILED"
else
    "$HERE/bin/zoria-helper" palette --kde >/dev/null 2>&1 && echo "palette --kde: ok" || echo "palette --kde: FAILED"
fi

line "lock screen"
if [ "$BACKEND" = "labwc" ]; then
    C="$HERE/integrations/labwc/hyprlock.conf"
    if [ -f "$C" ]; then echo "hyprlock config present: $C"; else echo "missing: $C"; fi
else
    D="${XDG_DATA_HOME:-$HOME/.local/share}/plasma/shells/org.kde.plasma.desktop"
    if [ -e "$D" ]; then
        echo "shadow package present:"
        ls -la "$D" | head -n 20
        echo "contents:"
        ls -la "$D/contents" 2>/dev/null | head -n 20
    else
        echo "no shadow package (stock Breeze lock screen) — install-lockscreen.sh not run since the cleanup"
    fi
    ls -la "$HOME/.config/zoria-extras/lockscreen" "$HOME/.config/gits-unix-extras/lockscreen" 2>/dev/null    # the second: installed before the rename
fi

line "screenshot log (last 30)"
tail -n 30 "$STATE/screenshot.log" 2>/dev/null || echo "none"

line "recorder"
ZORIA_COMPOSITOR="$BACKEND" sh "$HERE/scripts/record.sh" backend 2>&1 | sed 's/^/backend: /'

echo
echo "END"
cat "$OUT" >&3
echo "(also written to $OUT)" >&3
