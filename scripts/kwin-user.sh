#!/bin/sh
# kwin-user.sh — (re)load the generated KWin script that owns the user's own shortcuts
# (services/Shortcuts.qml writes it, TUNER → SHORTCUTS edits it).
# Everything here is user-level: one file in ~/.local/share and one key in kwinrc.
set -u

PKG="${HOME}/.local/share/kwin/scripts/revish-user"
MAIN="${PKG}/contents/code/main.js"
[ -f "$MAIN" ] || { echo "nothing to load"; exit 0; }

# keep it loaded across KWin restarts
for w in kwriteconfig6 kwriteconfig5; do
    if command -v "$w" >/dev/null 2>&1; then
        "$w" --file kwinrc --group Plugins --key revish-userEnabled true
        "$w" --file kwinrc --group Plugins --key gits-userEnabled false
        break
    fi
done

qd() {
    for b in qdbus6 qdbus qdbus-qt6; do
        if command -v "$b" >/dev/null 2>&1; then
            "$b" "$@" 2>/dev/null && return 0
        fi
    done
    return 1
}

qd org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript gits-user >/dev/null
qd org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript revish-user >/dev/null
ID=$(qd org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$MAIN" revish-user)

if [ -n "${ID:-}" ] && [ "$ID" -ge 0 ] 2>/dev/null; then
    qd org.kde.KWin "/Scripting/Script${ID}" org.kde.kwin.Script.run >/dev/null \
        || qd org.kde.KWin /Scripting org.kde.kwin.Scripting.start >/dev/null
    echo "shortcuts loaded (script ${ID})"
else
    qd org.kde.KWin /Scripting org.kde.kwin.Scripting.start >/dev/null \
        && echo "shortcuts loaded" || echo "kwin did not answer — log out and in, or reload the KWin scripts"
fi
