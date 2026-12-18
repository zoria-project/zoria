#!/bin/sh
# wl-paste supplies exactly one selection on stdin. Never reread a newer
# selection (it could be sensitive) and never restore after an explicit clear.
# Prefix empty snapshots too, so the line reader clears stale text.
if [ "$1" = snapshot ] || [ "$1" = live ]; then printf @; fi
case "${CLIPBOARD_STATE:-data}" in
data)
    if [ "$1" = snapshot ] || [ "$1" = live ]; then
        # The complete stream goes to history. Limit the in-memory FUSE copy
        # to 1 MiB. Drain large images, so tee never cuts history short.
        bash -c '
            if [ "$0" = snapshot ]; then tee >(cliphist store >&2); else cat; fi | {
                head -c 1048577 | od -An -v -tx1 | tr -d " \n"
                cat >/dev/null
                echo
            }
        ' "$1"
    else
        cliphist store
    fi ;;
nil)
    cat >/dev/null
    echo
    [ "$1" != live ] || exit 0
    # A browser (GTK's Firefox among them) clears the selection and then offers the new one: given back at once, the
    # last copy could land after the new offer and be what Ctrl+V pastes (ROADMAP 200). Only a clipboard still empty
    # a moment later lost its owner.
    sleep "${CLIP_KEEPER_SETTLE:-0.4}"
    ! wl-paste --list-types >/dev/null 2>&1 || exit 0
    last=$(cliphist list | head -n 1)
    [ -n "$last" ] || exit 0
    # wl-copy sniffs the decoded payload, including JPEG, PNG and text.
    printf '%s\n' "$last" | cliphist decode | wl-copy ;;
*)
    cat >/dev/null
    echo ;;
esac
