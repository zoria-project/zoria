#!/bin/sh
# Stage as the desktop user. Only explicit --apply and --restore invoke sudo.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cfg="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
theme=/usr/share/sddm/themes/revish
choice=/etc/sddm.conf.d/zz-revish.conf
mode=stage
case "${1:-}" in
    --apply|--preview|--restore) mode=${1#--}; shift ;;
    -h|--help) echo "Usage: install-sddm.sh [--preview|--apply|--restore] [PRESET]"; exit 0 ;;
    -*) echo "Unknown option: $1" >&2; exit 2 ;;
esac
[ "$#" -le 1 ] || exit 2
fail() { printf '%s\n' "$1" >&2; exit 1; }
selection() { printf '[Theme]\nCurrent=revish\n'; }
if [ "$mode" = restore ] || [ "$mode" = apply ]; then
    [ -z "${REVISH_TEST:-}" ] || fail "No system changes during a test session."
    if [ -e "$choice" ] || [ -L "$choice" ]; then
        [ ! -L "$choice" ] && [ -f "$choice" ] && [ "$(cat "$choice")" = "$(selection)" ] ||
            fail "Unrecognised SDDM settings in $choice. Left unchanged."
    fi
fi
if [ "$mode" = restore ]; then
    if [ -f "$choice" ]; then sudo rm -- "$choice"; fi
    echo "ZORIA override removed. SDDM will use its previous settings at next login."
    exit 0
fi

command -v sddm >/dev/null 2>&1 || fail "SDDM is not installed."
preset="${1:-$(cat "$cfg/revish/preset" 2>/dev/null || echo standard)}"
helper="$root/bin/revish-helper"
if [ ! -x "$helper" ] || [ -w "$root/tools/helper" ]; then
    sh "$root/scripts/build-helper.sh" --if-stale
fi
base="${XDG_CACHE_HOME:-$HOME/.cache}/revish/sddm"
mkdir -p "$base"
stage="$base/revish"
[ ! -L "$stage" ] || fail "Refusing a linked staging directory."
"$helper" adapter sddm stage "$preset" "$stage" >/dev/null
printf 'ZORIA  ·  SDDM  ·  %s\n  %s\n' "$preset" "$stage"
case "$mode" in
    preview) exec sddm-greeter-qt6 --test-mode --theme "$stage" ;;
    stage)
        printf 'Preview with %s --preview\nActivate with %s --apply\n' "$0" "$0"
        exit 0 ;;
esac
# A setting in the main configuration takes precedence over all drop-ins.
if [ -f /etc/sddm.conf ] && awk '
    /^[[:space:]]*\[/ { theme = ($0 ~ /^[[:space:]]*\[Theme\]/) }
    theme && /^[[:space:]]*Current[[:space:]]*=/ { found=1 }
    END { exit !found }
' /etc/sddm.conf; then
    fail "The Theme section in /etc/sddm.conf already sets Current. Left unchanged."
fi
[ ! -L "$theme" ] || fail "Refusing a linked system theme directory."
# Package-owned QML stays under the package manager. Only data files follow the user's preset.
if ! command -v pacman >/dev/null 2>&1 || ! pacman -Qoq "$theme/Main.qml" >/dev/null 2>&1; then
    for name in Main.qml metadata.desktop theme.conf; do
        sudo install -D -m 0644 "$stage/$name" "$theme/$name"
    done
fi
for name in background.png theme.conf.user; do
    sudo install -D -m 0644 -o "$(id -u)" "$stage/$name" "$theme/$name"
done
# Select the theme last. install -D creates the missing sddm.conf.d directory.
selection | sudo install -D -m 0644 /dev/stdin "$choice"
printf 'Selected ZORIA for the next login. To undo, run %s --restore\n' "$0"
