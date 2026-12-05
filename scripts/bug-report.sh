#!/bin/sh
# bug-report.sh — everything a bug report needs, in one folder: what the screen showed, what the shell, the compositor and
# the session logged, which versions run, which preset and settings are on. Meta+Shift+B, the launcher's "bug" command,
# or by hand:
#
#   sh scripts/bug-report.sh [--after SECONDS] [what happened]
#
# --after waits before the screenshot (the launcher passes it, so its own window is gone by then). The folder is
# ~/revish-bugs/<date-time>/ and nothing leaves the machine: look it over and send what you want to.
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
after=0
[ "${1:-}" = "--after" ] && { after=${2:-0}; shift 2; }
dir="$HOME/revish-bugs/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$dir" || exit 1
sleep "$after" 2>/dev/null || true
# the screen first, before a notification or anything else changes it
command -v grim >/dev/null 2>&1 && grim "$dir/screen.png" 2>/dev/null
[ $# -gt 0 ] && printf '%s\n' "$*" > "$dir/what-happened.txt"

{
    echo "date: $(date -Is)"
    echo "session: ${REVISH_COMPOSITOR:-kde?} (XDG_CURRENT_DESKTOP=${XDG_CURRENT_DESKTOP:-}, XDG_SESSION_TYPE=${XDG_SESSION_TYPE:-})"
    echo "checkout: $root"
    echo "revish: $(git -C "$root" describe --always --dirty 2>/dev/null || echo "not a git checkout")"
    echo "kernel: $(uname -r)"
    command -v pacman >/dev/null 2>&1 && pacman -Q hyprland hyprlock wayfire labwc quickshell qt6-base qt6-declarative mesa \
        xdg-desktop-portal xdg-desktop-portal-wlr xdg-desktop-portal-gtk pipewire 2>/dev/null
    Hyprland --version 2>/dev/null | head -n 1
} > "$dir/versions.txt"

# the shell: its own view of itself and its log (Quickshell keeps one per running instance)
qs -p "$root" ipc call action inspect > "$dir/shell-state.json" 2>&1
qs -p "$root" log --tail 600 > "$dir/shell.log" 2>&1

# the compositor
case "${REVISH_COMPOSITOR:-}" in
    hyprland)
        { echo "== configerrors"; hyprctl configerrors; echo "== monitors"; hyprctl monitors; echo "== clients"; hyprctl clients
          echo "== layers"; hyprctl layers; echo "== plugins"; hyprctl plugin list; } > "$dir/hyprland.txt" 2>&1
        hyprctl rollinglog > "$dir/hyprland.log" 2>&1 ;;
    wayfire)
        { echo "== outputs"; "$root/bin/revish-helper" wf window-rules/list-outputs
          echo "== views"; "$root/bin/revish-helper" wf window-rules/list-views; } > "$dir/wayfire.txt" 2>&1 ;;
    labwc)
        { echo "== workspaces"; "$root/bin/revish-workspaces" state; echo "== outputs"; wlr-randr; } > "$dir/labwc.txt" 2>&1 ;;
esac
# what the login manager kept of the session's own output (the compositor's messages on Wayfire and labwc)
[ -f "$HOME/.local/share/sddm/wayland-session.log" ] && tail -n 400 "$HOME/.local/share/sddm/wayland-session.log" > "$dir/wayland-session.log"
st="${REVISH_BASE_STATE_HOME:-${XDG_STATE_HOME:-$HOME/.local/state}}/revish"
[ -f "$st/session.log" ] && tail -n 400 "$st/session.log" > "$dir/session.log"          # started by the ReviSH greeter
command -v journalctl >/dev/null 2>&1 && journalctl --user -b --since "-30min" --no-pager -n 400 > "$dir/journal.txt" 2>&1

# the settings in force: the preset, the options, the shell's own settings file
cfg="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
for f in preset options.json shortcuts.json input.json labwc.json; do
    [ -f "$cfg/revish/$f" ] && cp "$cfg/revish/$f" "$dir/revish-$f"
done
key=$(printf '%s' "$root/shell.qml" | md5sum | cut -c1-32)
settings=$(find "${XDG_STATE_HOME:-$HOME/.local/state}" "${REVISH_BASE_STATE_HOME:-$HOME/.local/state}" -path "*by-shell/$key/settings.json" 2>/dev/null | head -n 1)
[ -n "$settings" ] && cp "$settings" "$dir/shell-settings.json"

sh "$root/scripts/selfcheck.sh" > "$dir/selfcheck.txt" 2>&1

command -v notify-send >/dev/null 2>&1 && notify-send -a ReviSH "Bug report saved" "$dir"
echo "$dir"
