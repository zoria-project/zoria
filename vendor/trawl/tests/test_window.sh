#!/bin/sh
# test_window.sh — TRAWL's window from the inside (test_window.cpp), the ad blocker's rules (test_blocker.cpp) and what is
# brought over from other browsers (test_bring.cpp): offscreen, in folders of their own. Nothing outside this machine is asked for anything.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx() { ${CXX:-c++} -std=c++17 -O1 -fPIC -Wall -Wextra "$@"; }
# shellcheck disable=SC2046
cxx $(pkg-config --cflags Qt6Core) tests/test_blocker.cpp $(pkg-config --libs Qt6Core) -o "$d/blocker" & one=$!
# shellcheck disable=SC2046
cxx $(pkg-config --cflags Qt6WebEngineWidgets Qt6Network Qt6Sql Qt6Test) tests/test_window.cpp $(pkg-config --libs Qt6WebEngineWidgets Qt6Network Qt6Sql Qt6Test) -o "$d/window" & two=$!
# shellcheck disable=SC2046
cxx $(pkg-config --cflags Qt6WebEngineWidgets Qt6Network Qt6Sql Qt6Test) tests/test_bring.cpp $(pkg-config --libs Qt6WebEngineWidgets Qt6Network Qt6Sql Qt6Test) -o "$d/bring"
wait $one; wait $two
"$d/blocker" > "$d/said-blocker" || { cat "$d/said-blocker"; exit 1; }
grep -v '^ok' "$d/said-blocker" || true
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$d/key.pem" -out "$d/crt.pem" -days 30 -subj /CN=stranger.example 2>/dev/null
mkdir "$d/run" "$d/bin"
printf '#!/bin/sh\n' > "$d/bin/notify-send"; cp "$d/bin/notify-send" "$d/bin/qs"; cp "$d/bin/qs" "$d/bin/xdg-open"; cp "$d/bin/qs" "$d/bin/xdg-settings"
chmod +x "$d/bin/"*
inside() {                                                        # NAME: in a home of its own
    h="$d/home-$1"; mkdir "$h" "$h/run"; chmod 700 "$h/run"
    env -u WAYLAND_DISPLAY -u DISPLAY QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic HOME="$h" REAL_HOME="$HOME" XDG_RUNTIME_DIR="$h/run" \
        XDG_CONFIG_HOME="$h/config" XDG_DATA_HOME="$h/data" XDG_CACHE_HOME="$h/cache" XDG_STATE_HOME="$h/state" PATH="$d/bin:/usr/bin:/bin" \
        QTWEBENGINE_CHROMIUM_FLAGS="--disable-gpu" DBUS_SESSION_BUS_ADDRESS=unix:path="$d/no-bus" TEST_CERT="$d/crt.pem" TEST_KEY="$d/key.pem" \
        timeout 150 "$d/$1" 2>"$h/log" || { code=$?; grep -v "dbus\|GPU\|Rhi\|RHI" "$h/log" | tail -25; return $code; }
}
inside bring > "$d/said" & one=$!                                 # each in its own home, so both at once
code=0
inside window || code=$?
wait $one || code=$?
cat "$d/said"
exit $code
