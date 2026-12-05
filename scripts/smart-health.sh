#!/bin/sh
# smart-health.sh — one line per physical disk: device|model|size|bus|health
# Run as root (pkexec) from the admin panel.
lsblk -dnpo NAME,TYPE | while read -r dev type; do
    [ "$type" = "disk" ] || continue
    case "$dev" in /dev/zram*|/dev/loop*) continue ;; esac
    health=$(smartctl -H "$dev" 2>/dev/null | grep -iE "overall-health|SMART Health Status" | sed 's/.*: *//')
    printf '%s|%s|%s|%s|%s\n' "$dev" "$(lsblk -dno MODEL "$dev" | xargs)" "$(lsblk -dno SIZE "$dev" | xargs)" \
        "$(lsblk -dno TRAN "$dev" | xargs)" "${health:-unknown}"
done
