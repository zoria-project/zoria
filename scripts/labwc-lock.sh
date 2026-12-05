#!/bin/sh
# Lock the session with hyprlock and the preset's generated look (revish-helper's lock screen); a plain one until it exists.
#
# Never a second hyprlock while one runs (idle lock, then the lock before sleep; Meta+L on top of it): hyprlock opens its
# PAM conversation as soon as it starts, and one that cannot take the lock ends it unanswered, which PAM counts as a
# failed login. Three of those and pam_faillock locks the account for ten minutes: the right password is refused too.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
pgrep -u "$(id -u)" -x hyprlock >/dev/null 2>&1 && exit 0
cfg="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}/revish/hyprlock.conf"
[ -f "$cfg" ] || cfg="$here/integrations/labwc/hyprlock.conf"       # every session uses the preset's lock screen once it exists
exec hyprlock -c "$cfg"
