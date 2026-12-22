#!/bin/sh
# test_window.sh — TRAWL's window from the inside (test_window.cpp) and the ad blocker's rules (test_blocker.cpp),
# offscreen, in folders of their own. Nothing outside this machine is asked for anything.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx() { ${CXX:-c++} -std=c++17 -O1 -fPIC -Wall -Wextra "$@"; }
# shellcheck disable=SC2046
cxx $(pkg-config --cflags Qt6Core) tests/test_blocker.cpp $(pkg-config --libs Qt6Core) -o "$d/blocker" &
# shellcheck disable=SC2046
cxx $(pkg-config --cflags Qt6WebEngineWidgets Qt6Network Qt6Test) tests/test_window.cpp $(pkg-config --libs Qt6WebEngineWidgets Qt6Network Qt6Test) -o "$d/window"
wait $!
"$d/blocker" | grep -v '^ok' || true
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$d/key.pem" -out "$d/crt.pem" -days 30 -subj /CN=stranger.example 2>/dev/null
mkdir "$d/run" "$d/bin"
printf '#!/bin/sh\n' > "$d/bin/notify-send"; cp "$d/bin/notify-send" "$d/bin/qs"; cp "$d/bin/qs" "$d/bin/xdg-open"; cp "$d/bin/qs" "$d/bin/xdg-settings"
chmod +x "$d/bin/"*
env -u WAYLAND_DISPLAY -u DISPLAY QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic HOME="$d" XDG_RUNTIME_DIR="$d/run" \
    XDG_CONFIG_HOME="$d/config" XDG_DATA_HOME="$d/data" XDG_CACHE_HOME="$d/cache" XDG_STATE_HOME="$d/state" PATH="$d/bin:/usr/bin:/bin" \
    QTWEBENGINE_CHROMIUM_FLAGS="--disable-gpu" DBUS_SESSION_BUS_ADDRESS=unix:path="$d/no-bus" TEST_CERT="$d/crt.pem" TEST_KEY="$d/key.pem" \
    timeout 150 "$d/window" 2>"$d/log" || { code=$?; grep -v "dbus\|GPU\|Rhi\|RHI" "$d/log" | tail -25; exit $code; }
