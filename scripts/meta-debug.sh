#!/bin/sh
# Diagnose and repair the ReviSH bare-Meta shortcut on Plasma 6.1+.
set -u

action="['kwin', 'revish-launcher', 'KWin', 'ReviSH: Launcher']"
meta=16777250
state="${XDG_STATE_HOME:-$HOME/.local/state}/revish"
mkdir -p "$state"

have() { command -v "$1" >/dev/null 2>&1; }
runtime() {
    echo "== KGLOBALACCEL RUNTIME =="
    gdbus call --session --dest org.kde.kglobalaccel --object-path /kglobalaccel \
        --method org.kde.KGlobalAccel.shortcutKeys "$action" 2>&1 || true
    echo "== OWNER OF BARE META =="
    gdbus call --session --dest org.kde.kglobalaccel --object-path /kglobalaccel \
        --method org.kde.KGlobalAccel.globalShortcutsByKey \
        "([$meta, 0, 0, 0],)" "(0,)" 2>&1 || true
}

status() {
    echo "== SYSTEM =="
    kwin_wayland --version 2>/dev/null || true
    printf 'session=%s desktop=%s\n' "${XDG_SESSION_TYPE:-?}" "${XDG_CURRENT_DESKTOP:-?}"
    echo "== FILE CONFIG =="
    printf 'kwinrc Meta: '
    kreadconfig6 --file kwinrc --group ModifierOnlyShortcuts --key Meta 2>/dev/null || true
    printf 'revish-launcher: '
    kreadconfig6 --file kglobalshortcutsrc --group kwin --key revish-launcher 2>/dev/null || true
    printf 'Plasma launcher: '
    kreadconfig6 --file kglobalshortcutsrc --group plasmashell --key 'activate application launcher' 2>/dev/null || true
    runtime
}

capture() {
    seconds=${1:-20}
    case "$seconds" in *[!0-9]*|'') seconds=20 ;; esac
    log="$state/meta-debug-$(date +%Y%m%d-%H%M%S).log"
    status >"$log" 2>&1
    {
        echo "== TEST INSTRUCTIONS =="
        echo "Focus the wev window. Press and release Meta, then press Meta+Space."
        echo "The test closes automatically after ${seconds}s."
        echo "== RAW WAYLAND EVENTS =="
    } | tee -a "$log"

    dbus-monitor --session \
        "type='method_call',interface='org.freedesktop.DBus',member='NameHasOwner'" \
        >>"$log" 2>&1 & monitor_pid=$!

    if have wev; then
        timeout "$seconds" wev 2>&1 | tee -a "$log" || true
    else
        echo "wev is not installed" | tee -a "$log"
    fi
    kill "$monitor_pid" 2>/dev/null || true
    wait "$monitor_pid" 2>/dev/null || true
    echo "== RECENT KWIN/KGLOBALACCEL LOG ==" >>"$log"
    journalctl --user -b --since "-${seconds} seconds" --no-pager 2>/dev/null \
        | grep -Ei 'kwin|kglobalaccel|revish-launcher' >>"$log" || true
    echo "Log: $log"
}

fix() {
    log="$state/meta-fix-$(date +%Y%m%d-%H%M%S).log"
    {
        echo "Assigning bare Meta through the Plasma 6 KGlobalAccel v2 API..."
        gdbus call --session --dest org.kde.kglobalaccel --object-path /kglobalaccel \
            --method org.kde.KGlobalAccel.setShortcutKeys "$action" \
            "[([$meta, 0, 0, 0],)]" 4
        runtime
    } 2>&1 | tee "$log"
}

case "${1:-status}" in
    status) status ;;
    capture) capture "${2:-20}" ;;
    fix) fix ;;
    *) echo "usage: $0 [status|capture [seconds]|fix]" >&2; exit 2 ;;
esac
