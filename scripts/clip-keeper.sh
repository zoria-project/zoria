#!/bin/sh
# clip-keeper.sh — run by `wl-paste --watch` on every clipboard change.
#
# Wayland clipboards die with the app that copied (spectacle -b exits right after a
# capture, closing a window drops what it copied). Klipper normally re-offers the last
# entry; without Plasma panels nothing does. This keeper:
#   * data      -> store the new content in cliphist
#   * nil/clear -> put the newest cliphist entry back, so Ctrl+V keeps working
#   * sensitive -> ignore (password managers mark their copies as sensitive)
case "${CLIPBOARD_STATE:-data}" in
data)
    cliphist store
    ;;
nil|clear)
    cat >/dev/null
    last=$(cliphist list | head -n 1)
    [ -n "$last" ] || exit 0
    case "$last" in
        # an image entry: putting it back as text/plain poisons the clipboard for every
        # app (Ctrl+V pastes PNG bytes), so it goes back with its real type
        *"binary data"*png*|*"binary data"*jpeg*|*"binary data"*jpg*)
            printf '%s\n' "$last" | cliphist decode | wl-copy --type image/png ;;
        *"binary data"*)
            : ;;
        *)
            printf '%s\n' "$last" | cliphist decode | wl-copy ;;
    esac
    ;;
*)
    cat >/dev/null
    ;;
esac
