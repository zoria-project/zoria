#!/bin/sh
# record.sh — screen recording and GIFs.
#
#   record.sh backend                       -> wlroots | gsr | spectacle | none
#   record.sh run <mode> <file> <fps> <audio 0|1> [place]
#        place, in ZORIA's own sessions: an output's name for a screen, "x,y WxH" for a region or a window
#        runs in the FOREGROUND so the shell owns it (services/Rec.qml): a TERM is turned
#        into an INT for the recorder, which is what makes it finalise the file cleanly.
#   record.sh gif <in> <out> [start] [duration] [width] [fps]
#
# On Wayfire, Hyprland and labwc wf-recorder does it. KWin implements no wlr-screencopy, so wf-recorder and friends are out. What works here is
# gpu-screen-recorder through the desktop portal (best: proper start/stop, small files), and
# Spectacle's own recorder as a fallback — that one you stop from its notification/tray.
set -u

# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
backend() {
    if case "${ZORIA_COMPOSITOR:-}" in labwc|hyprland|wayfire) true ;; *) false ;; esac && command -v wf-recorder >/dev/null 2>&1; then echo wlroots
    elif command -v gpu-screen-recorder >/dev/null 2>&1; then echo gsr
    elif command -v spectacle >/dev/null 2>&1 && spectacle --help 2>&1 | grep -q -- "--record"; then echo spectacle
    else echo none
    fi
}

case "${1:-backend}" in
backend)
    backend
    ;;
run)
    mode=${2:-region}
    file=${3:-$HOME/Videos/zoria.mp4}
    fps=${4:-60}
    audio=${5:-0}
    place=${6:-}
    mkdir -p "$(dirname "$file")"
    b=$(backend)
    case "$b" in
    wlroots)
        # -D: every frame, not only those where something changed. Without it a still region gave a file with no picture
        # at all, and a recording ended at its last movement
        set -- -D -f "$file" -r "$fps"
        if [ "$mode" = region ] || [ "$mode" = window ]; then
            [ -n "$place" ] || place=$(slurp) || exit 0            # run by hand
            set -- "$@" -g "$place"
        elif [ -n "$place" ]; then set -- "$@" -o "$place"
        fi
        # what the speakers play: a bare --audio is the default input, which is the microphone
        [ "$audio" = "1" ] && set -- "$@" --audio-backend=pulse --audio=@DEFAULT_MONITOR@
        wf-recorder "$@" & pid=$!
        trap 'kill -INT "$pid" 2>/dev/null' TERM INT
        wait "$pid"
        wait "$pid" 2>/dev/null || true
        ;;
    gsr)
        # the portal asks which screen/window/region to share
        set -- -w portal -f "$fps" -o "$file"
        [ "$audio" = "1" ] && set -- "$@" -a default_output
        gpu-screen-recorder "$@" &
        pid=$!
        # stop cleanly on TERM (quickshell) and on INT
        trap 'kill -INT "$pid" 2>/dev/null' TERM INT
        wait "$pid"
        rc=$?
        # give it a moment to write the trailer
        n=0
        while [ "$n" -lt 25 ] && kill -0 "$pid" 2>/dev/null; do sleep 0.2; n=$((n + 1)); done
        echo "gsr exit=$rc file=$file"
        ;;
    spectacle)
        case "$mode" in
            screen|full) m=screen ;;
            window) m=window ;;
            *) m=region ;;
        esac
        spectacle -b -n --record "$m" -o "$file" &
        pid=$!
        trap 'kill -INT "$pid" 2>/dev/null; pkill -INT -x spectacle 2>/dev/null' TERM INT
        wait "$pid"
        echo "spectacle recording handed over — stop it from its own notification if it keeps going"
        ;;
    *)
        echo "no screen recorder available — install gpu-screen-recorder (portal, works on KWin)" >&2
        exit 1
        ;;
    esac
    ;;
gif)
    in=${2:-}
    out=${3:-}
    start=${4:-0}
    dur=${5:-0}
    width=${6:-640}
    fps=${7:-15}
    [ -f "$in" ] || { echo "no such file: $in" >&2; exit 1; }
    command -v ffmpeg >/dev/null 2>&1 || { echo "ffmpeg is not installed" >&2; exit 1; }
    [ -n "$out" ] || out="${in%.*}.gif"
    set -- -y -hide_banner -loglevel error
    [ "$start" != "0" ] && set -- "$@" -ss "$start"
    set -- "$@" -i "$in"
    [ "$dur" != "0" ] && set -- "$@" -t "$dur"
    filter="fps=${fps},scale=${width}:-1:flags=lanczos,split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=3"
    ffmpeg "$@" -filter_complex "$filter" -loop 0 "$out" || exit 1
    echo "$out"
    ;;
*)
    echo "usage: record.sh backend | run <mode> <file> <fps> <audio> | gif <in> <out> [start] [dur] [w] [fps]" >&2
    exit 1
    ;;
esac
