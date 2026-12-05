#!/bin/sh
# fix-shortcuts.sh — one desktop, one shortcut system.
#
# This setup ended up with two of them fighting over the same keys:
#   * the KWin script (kwin/revish-shortcuts) — the current mechanism
#   * older command-shortcuts: ~/.local/share/applications/net.local.gits-*.desktop,
#     each registering the SAME key through kglobalaccel's "services" component
# kglobalaccel gives a key to one component only, so Print (and Meta, Meta+Esc, …)
# worked or did nothing depending on which one registered first that session.
#
# It also drops shortcuts left behind by a binding the shell no longer knows about —
# a stale global "Shift+N" swallows every capital N you type.
#
#   sh fix-shortcuts.sh          clean up (asks nothing, changes only your own config)
#   sh fix-shortcuts.sh list     just show what it would touch
set -u

APPS="$HOME/.local/share/applications"
W=""
for b in kwriteconfig6 kwriteconfig5; do command -v "$b" >/dev/null 2>&1 && { W="$b"; break; }; done
R=""
for b in kreadconfig6 kreadconfig5; do command -v "$b" >/dev/null 2>&1 && { R="$b"; break; }; done

SERVICES="admin clipboard control launcher media night shot-clip shot-full shot-region"

echo "== old command-shortcuts (.desktop + kglobalaccel entries)"
found=0
for s in $SERVICES; do
    f="$APPS/net.local.gits-$s.desktop"
    [ -f "$f" ] || continue
    found=$((found + 1))
    echo "   $f"
done
[ "$found" = 0 ] && echo "   none left"

echo "== shortcuts of bindings the shell no longer has"
stale=$(grep -o '^gits-u-[a-z0-9-]*' "$HOME/.config/kglobalshortcutsrc" 2>/dev/null)
[ -n "$stale" ] && printf '   %s\n' $stale || echo "   none"

[ "${1:-run}" = list ] && exit 0

for s in $SERVICES; do
    rm -f "$APPS/net.local.gits-$s.desktop"
    [ -n "$W" ] && "$W" --file kglobalshortcutsrc --group services \
        --group "net.local.gits-$s.desktop" --key _launch --delete 2>/dev/null
done
for k in $stale; do
    [ -n "$W" ] && "$W" --file kglobalshortcutsrc --group kwin --key "$k" --delete 2>/dev/null
done

echo "== reloading"
systemctl --user restart plasma-kglobalaccel.service 2>/dev/null ||
    systemctl --user restart plasma-kglobalacceld.service 2>/dev/null ||
    { kquitapp6 kglobalacceld 2>/dev/null; sleep 1; setsid kglobalacceld >/dev/null 2>&1 & }
sleep 1
for b in qdbus6 qdbus qdbus-qt6; do
    command -v "$b" >/dev/null 2>&1 && "$b" org.kde.KWin /KWin reconfigure >/dev/null 2>&1 && break
done

cat <<'MSG'

done. Now log out and back in — that is what makes KWin register its shortcuts once,
into a kglobalaccel with no leftovers. After logging back in:

  * Print  -> region to the clipboard
  * Meta   -> free again (TUNER -> INPUT -> "Meta alone opens" if you want it back)
  * capital N -> types a capital N

MSG
