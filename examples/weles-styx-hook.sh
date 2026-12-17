#!/bin/sh
# weles-styx-hook.sh — take over STYX for one Weles tab, the acme way (README "Windows as files").
#
# While this runs, Ctrl+Enter or Ctrl+click on a selection in that tab comes here instead of STYX:
#   !COMMAND     runs COMMAND in the file's folder and appends its output under the text
#   #123         opens issue 123 of $STYX_REPO (owner/name) on GitHub, when STYX_REPO is set
#   anything else goes back to Weles, which does what STYX would have done
#
#   sh examples/weles-styx-hook.sh [ID]      ID: the tab (default: the one in front); Ctrl+C gives STYX back
set -u
W=${WELES_FS:-${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/weles/current}
[ -d "$W" ] || { echo "no Weles file server at $W (is revish-weles running?)" >&2; exit 1; }
id=${1:-$(cat "$W/focus")}
[ -e "$W/$id/event" ] || { echo "no tab $id in $W/index" >&2; exit 1; }
dir=$(dirname "$(cut -d' ' -f1 "$W/$id/tag")")
echo "STYX of tab $id ($(cut -d' ' -f1 "$W/$id/tag")) comes here; Ctrl+C to give it back"

exec 3<>"$W/$id/event"
while IFS= read -r line <&3; do
    # "c1c2q0 q1 flag n text": M = mouse or keys, X = execute (STYX); I and D are edits, left alone
    case "$line" in MX*) ;; *) continue ;; esac
    head=${line#??}
    q0=${head%% *}; rest=${head#* }
    q1=${rest%% *}; rest=${rest#* }
    rest=${rest#* }                                   # flag
    n=${rest%% *}; text=${rest#* }
    [ "$n" = 0 ] && text=$(printf '#%s,#%s' "$q0" "$q1" > "$W/$id/addr" && cat "$W/$id/xdata")   # long: fetched
    case "$text" in
        '!'*)
            cmd=${text#!}
            echo "run: $cmd"
            out=$(cd "$dir" 2>/dev/null; sh -c "$cmd" 2>&1)
            printf '\n$ %s\n%s\n' "$cmd" "$out" >> "$W/$id/body" ;;
        '#'[0-9]*)
            if [ -n "${STYX_REPO:-}" ]; then
                xdg-open "https://github.com/$STYX_REPO/issues/${text#\#}" >/dev/null 2>&1 &
                echo "issue ${text#\#} of $STYX_REPO"
            else printf 'MX%s %s\n' "$q0" "$q1" >&3; fi ;;
        *)  printf 'MX%s %s\n' "$q0" "$q1" >&3 ;;      # back to Weles: STYX as usual
    esac
done
