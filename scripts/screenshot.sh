#!/bin/sh
# Every wlroots-style session (labwc, Hyprland, Wayfire) takes grim + slurp; only KWin needs Spectacle.
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
case "${ZORIA_COMPOSITOR:-}" in labwc|hyprland|wayfire) exec "$(dirname "$0")/../bin/zoria-helper" labwc screenshot "$@" ;; esac
# Reliable Spectacle capture for Plasma/Wayland.
# Uses a unique output file and validates it before saving/copying.
set -u

mode=${1:-}
requested_dir=${2:-Pictures/Screenshots}
delay=${3:-0}
# A region selector started directly from a global key can consume the still
# pending Print release and cancel immediately. Match the working SHOT popup.
case "$mode:$delay" in
    region*:0) delay=250 ;;
esac
case "$requested_dir" in
    /*) dir=$requested_dir ;;
    \~/*) dir=$HOME/${requested_dir#\~/} ;;
    *) dir=$HOME/$requested_dir ;;
esac

state="${XDG_STATE_HOME:-$HOME/.local/state}/zoria"
cache="${XDG_CACHE_HOME:-$HOME/.cache}/zoria"
mkdir -p "$dir" "$state" "$cache"
# Notification history keeps these paths for its thumbnails. Keep a bounded
# cache instead of deleting the image while its notification is still alive.
find "$cache" -maxdepth 1 -type f -name 'shot-*.png' -printf '%T@ %p\n' 2>/dev/null \
    | sort -rn | awk 'NR > 120 { sub(/^[^ ]+ /, ""); print }' \
    | while IFS= read -r stale; do [ -n "$stale" ] && rm -f -- "$stale"; done
log="$state/screenshot.log"
exec 2>>"$log"
echo "--- $(date '+%F %T') mode=$mode delay=$delay backend=spectacle-hybrid" >>"$log"

if ! command -v spectacle >/dev/null 2>&1; then
    echo "spectacle is not installed" >>"$log"
    notify-send -a Screenshot "Screenshot failed" "Spectacle is not installed" 2>/dev/null || true
    exit 1
fi

# Spectacle 6.7 accepts --output for full/window shots, but its interactive
# region path may return success without writing that file. Clipboard capture
# is the reliable API for regions. Watch for a fresh image selection instead of
# holding a minute-long lock. A new request replaces an abandoned waiter.
if [ "$mode" = "region" ] || [ "$mode" = "region-clip" ]; then
    if ! command -v wl-copy >/dev/null 2>&1 || ! command -v wl-paste >/dev/null 2>&1; then
        echo "region capture needs wl-copy and wl-paste" >>"$log"
        notify-send -a Screenshot "Screenshot failed" "wl-clipboard is required for region capture" 2>/dev/null || true
        exit 1
    fi

    pidfile="$state/screenshot-region.pid"
    if [ -r "$pidfile" ]; then
        oldpid=$(cat "$pidfile" 2>/dev/null || true)
        case "$oldpid" in
            *[!0-9]*|'') ;;
            *)
                oldcmd=$(tr '\0' ' ' <"/proc/$oldpid/cmdline" 2>/dev/null || true)
                case "$oldcmd" in
                    *scripts/screenshot.sh*)
                        echo "replacing abandoned region waiter pid=$oldpid" >>"$log"
                        kill "$oldpid" 2>/dev/null || true
                        ;;
                esac
                ;;
        esac
    fi
    echo $$ >"$pidfile"

    file="$cache/shot-$(date +%s%N)-$$.png"
    rm -f "$file"
    before=$(wl-paste --type image/png 2>/dev/null | cksum 2>/dev/null || true)

    watch_pid=""
    cleanup_region() {
        [ -n "$watch_pid" ] && kill "$watch_pid" 2>/dev/null || true
        rm -f "$file.part"
        if [ "$(cat "$pidfile" 2>/dev/null || true)" = "$$" ]; then rm -f "$pidfile"; fi
    }
    trap 'cleanup_region; exit 0' INT TERM HUP
    trap 'cleanup_region' EXIT

    wl-paste --type image/png --watch sh -c '
        dest=$1
        before=$2
        tmp="$dest.part"
        cat >"$tmp"
        current=$(cksum <"$tmp" 2>/dev/null || true)
        if [ -s "$tmp" ] && [ "$current" != "$before" ]; then
            mv -f "$tmp" "$dest"
        else
            rm -f "$tmp"
        fi
    ' sh "$file" "$before" >>"$log" 2>&1 &
    watch_pid=$!
    sleep 0.1

    spectacle --background --nonotify --copy-image --region --delay "$delay" >>"$log" 2>&1
    rc=$?

    n=0
    # Spectacle has already returned at this point. Allow a short clipboard flush,
    # but do not leave a cancelled selector and wl-paste watcher alive for a minute.
    while [ "$n" -lt 25 ]; do
        [ -s "$file" ] && break
        sleep 0.2
        n=$((n + 1))
    done
    [ -n "$watch_pid" ] && kill "$watch_pid" 2>/dev/null || true
    watch_pid=""

    if [ ! -s "$file" ] \
        || { command -v file >/dev/null 2>&1 && ! file -b "$file" | grep -qi 'PNG image data'; }; then
        rm -f "$file"
        echo "region capture failed or cancelled (exit=$rc, waited=$((n / 5))s)" >>"$log"
        exit 0
    fi

    echo "got region: $(stat -c %s "$file" 2>/dev/null) bytes (exit=$rc, waited=$((n / 5))s)" >>"$log"
    if [ "$mode" = "region-clip" ]; then
        wl-copy --type image/png <"$file"
        echo "copied region to clipboard" >>"$log"
        notify-send -a Screenshot -i "$file" "Screenshot copied" "region → clipboard" 2>/dev/null || true
        : # keep the cached PNG while notification history references it
    else
        out="$dir/zoria-$(date +%Y%m%d-%H%M%S)-$$.png"
        mv "$file" "$out"
        echo "saved $out" >>"$log"
        notify-send -a Screenshot -i "$out" "Screenshot saved" "$out" 2>/dev/null || true
    fi
    exit 0
fi

case "$mode" in
    full|full-clip) flag=--fullscreen ;;
    window) flag=--activewindow ;;
    *) echo "unknown mode: $mode" >>"$log"; exit 2 ;;
esac

file="$cache/shot-$(date +%s%N)-$$.png"
marker="$cache/shot-marker-$$"
rm -f "$file"
: >"$marker"

# Do not use --new-instance here: in Spectacle 6 it explicitly starts a GUI instance
# and can exit successfully without honouring --background/--output.
spectacle --background --nonotify --output "$file" "$flag" --delay "$delay" >>"$log" 2>&1
rc=$?
exec 9>&- 2>/dev/null || true

# Some Spectacle builds save an interactive region to lastImageSaveLocation even when
# --output is ignored. Accept it only if this capture created/updated it.
if [ ! -s "$file" ] && command -v kreadconfig6 >/dev/null 2>&1; then
    fallback=$(kreadconfig6 --file spectaclerc --group ImageSave --key lastImageSaveLocation 2>/dev/null || true)
    case "$fallback" in
        file://*) fallback=${fallback#file://} ;;
    esac
    if [ -n "$fallback" ] && [ -s "$fallback" ] && [ "$fallback" -nt "$marker" ]; then
        if cp -- "$fallback" "$file"; then
            echo "recovered Spectacle output: $fallback" >>"$log"
        fi
    fi
fi
rm -f "$marker"

if [ "$rc" -ne 0 ] || [ ! -s "$file" ]; then
    echo "capture failed or cancelled (exit=$rc)" >>"$log"
    rm -f "$file"
    [ "$rc" -eq 0 ] && exit 0
    notify-send -a Screenshot "Screenshot failed" "Spectacle exited with code $rc" 2>/dev/null || true
    exit "$rc"
fi

# Never propagate a partial/corrupt output.
if command -v file >/dev/null 2>&1 && ! file -b "$file" | grep -qi 'PNG image data'; then
    echo "invalid image: $(file -b "$file" 2>/dev/null)" >>"$log"
    rm -f "$file"
    notify-send -a Screenshot "Screenshot failed" "Spectacle returned an invalid image" 2>/dev/null || true
    exit 1
fi

size=$(stat -c %s "$file" 2>/dev/null || echo 0)
echo "got image: $size bytes (spectacle exit=$rc)" >>"$log"

case "$mode" in
    *-clip)
        if ! command -v wl-copy >/dev/null 2>&1 || ! wl-copy --type image/png <"$file"; then
            echo "wl-copy failed" >>"$log"
            rm -f "$file"
            notify-send -a Screenshot "Screenshot failed" "Could not copy the image" 2>/dev/null || true
            exit 1
        fi
        echo "copied to clipboard" >>"$log"
        notify-send -a Screenshot -i "$file" "Screenshot copied" "$mode → clipboard" 2>/dev/null || true
        : # keep the cached PNG while notification history references it
        ;;
    *)
        out="$dir/zoria-$(date +%Y%m%d-%H%M%S)-$$.png"
        if ! mv "$file" "$out"; then
            cp "$file" "$out" && rm -f "$file"
        fi
        echo "saved $out" >>"$log"
        notify-send -a Screenshot -i "$out" "Screenshot saved" "$out" 2>/dev/null || true
        ;;
esac
