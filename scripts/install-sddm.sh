#!/bin/sh
# Stage as the desktop user. Only explicit --apply and --restore invoke sudo.
set -eu
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cfg="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
theme=/usr/share/sddm/themes/zoria
choice=/etc/sddm.conf.d/zz-zoria.conf
mode=stage
case "${1:-}" in
    --apply|--preview|--restore) mode=${1#--}; shift ;;
    -h|--help) echo "Usage: install-sddm.sh [--preview|--apply|--restore] [PRESET]"; exit 0 ;;
    -*) echo "Unknown option: $1" >&2; exit 2 ;;
esac
[ "$#" -le 1 ] || exit 2
fail() { printf '%s\n' "$1" >&2; exit 1; }
selection() { printf '[Theme]\nCurrent=zoria\n'; }
if [ "$mode" = restore ] || [ "$mode" = apply ]; then
    [ -z "${ZORIA_TEST:-}" ] || fail "No system changes during a test session."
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
preset="${1:-$(cat "$cfg/zoria/preset" 2>/dev/null || echo standard)}"
helper="$root/bin/zoria-helper"
if [ ! -x "$helper" ] || [ -w "$root/tools/helper" ]; then
    sh "$root/scripts/build-helper.sh" --if-stale
fi
base="${XDG_CACHE_HOME:-$HOME/.cache}/zoria/sddm"
mkdir -p "$base"
stage="$base/zoria"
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
