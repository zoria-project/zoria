#!/bin/sh
# test_window.sh — TRAWL's window from the inside (test_window.cpp), the ad blocker's rules (test_blocker.cpp), what is
# brought over from other browsers (test_bring.cpp), told to a launcher (test_find.cpp), the feeds of sites (test_feeds.cpp),
# the sign-in passwords (test_passwords.cpp, on buses of its own with a stand-in keyring) and gemini and gopher
# (test_smallnet.cpp): offscreen, in folders of their own. Nothing outside this machine is asked for anything, nor is your keyring.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
bus=
trap '[ -z "$bus" ] || kill $bus 2>/dev/null; rm -rf "$d"' EXIT
cxx() { ${CXX:-c++} -std=c++17 -O1 -fPIC -Wall -Wextra "$@"; }
mods="Qt6WebEngineWidgets Qt6Network Qt6Sql Qt6DBus libgcrypt Qt6Test"
# shellcheck disable=SC2046
cxx $(pkg-config --cflags Qt6Core) tests/test_blocker.cpp $(pkg-config --libs Qt6Core) -o "$d/blocker" & one=$!
# shellcheck disable=SC2046,SC2086
cxx $(pkg-config --cflags $mods) tests/test_window.cpp $(pkg-config --libs $mods) -o "$d/window" & two=$!
# shellcheck disable=SC2046,SC2086
cxx $(pkg-config --cflags $mods) tests/test_bring.cpp $(pkg-config --libs $mods) -o "$d/bring"
wait $one; wait $two
# shellcheck disable=SC2046,SC2086
cxx $(pkg-config --cflags $mods) tests/test_find.cpp $(pkg-config --libs $mods) -o "$d/find" & one=$!
# shellcheck disable=SC2046,SC2086
cxx $(pkg-config --cflags $mods) tests/test_passwords.cpp $(pkg-config --libs $mods) -o "$d/passwords" & two=$!
# shellcheck disable=SC2046,SC2086
cxx $(pkg-config --cflags $mods) tests/test_smallnet.cpp $(pkg-config --libs $mods) -o "$d/smallnet" & three=$!
# shellcheck disable=SC2046,SC2086
cxx $(pkg-config --cflags $mods) tests/test_feeds.cpp $(pkg-config --libs $mods) -o "$d/feeds"
wait $one; wait $two; wait $three
"$d/blocker" > "$d/said-blocker" || { cat "$d/said-blocker"; exit 1; }
grep -v '^ok' "$d/said-blocker" || true
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$d/key.pem" -out "$d/crt.pem" -days 30 -subj /CN=stranger.example 2>/dev/null
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$d/key2.pem" -out "$d/crt2.pem" -days 30 -subj /CN=stranger.example 2>/dev/null
mkdir "$d/run" "$d/bin"
printf '#!/bin/sh\n' > "$d/bin/notify-send"; cp "$d/bin/notify-send" "$d/bin/qs"; cp "$d/bin/qs" "$d/bin/xdg-open"; cp "$d/bin/qs" "$d/bin/xdg-settings"
chmod +x "$d/bin/"*
inside() {                                                        # NAME [BUS]: in a home of its own
    h="$d/home-$1"; mkdir "$h" "$h/run"; chmod 700 "$h/run"
    env -u WAYLAND_DISPLAY -u DISPLAY QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic HOME="$h" REAL_HOME="$HOME" XDG_RUNTIME_DIR="$h/run" \
        XDG_CONFIG_HOME="$h/config" XDG_DATA_HOME="$h/data" XDG_CACHE_HOME="$h/cache" XDG_STATE_HOME="$h/state" PATH="$d/bin:/usr/bin:/bin" \
        QTWEBENGINE_CHROMIUM_FLAGS="--disable-gpu" DBUS_SESSION_BUS_ADDRESS=unix:path="$d/${2:-no-bus}" TEST_CERT="$d/crt.pem" TEST_KEY="$d/key.pem" TEST_CERT2="$d/crt2.pem" TEST_KEY2="$d/key2.pem" \
        timeout 150 "$d/$1" 2>"$h/log" || { code=$?; grep -v "dbus\|GPU\|Rhi\|RHI" "$h/log" | tail -25; return $code; }
}
# a bus that starts nothing by itself: it knows no service files
cat > "$d/bus.conf" <<CONF
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:path=$d/bus</listen><auth>EXTERNAL</auth>
<policy context="default"><allow send_destination="*"/><allow receive_sender="*"/><allow own="*"/></policy></busconfig>
CONF
sed "s|$d/bus|$d/bus2|" "$d/bus.conf" > "$d/bus2.conf"
dbus-daemon --config-file="$d/bus.conf" --nofork --nopidfile 2>/dev/null & bus=$!
dbus-daemon --config-file="$d/bus2.conf" --nofork --nopidfile 2>/dev/null & bus="$bus $!"
i=0; until { [ -S "$d/bus" ] && [ -S "$d/bus2" ]; } || [ $i -ge 50 ]; do sleep 0.1; i=$((i + 1)); done
ln "$d/passwords" "$d/offer"                                       # the same program: what a sign-in typed by hand comes to
inside bring > "$d/said" & one=$!                                 # each in its own home, so all at once
inside find > "$d/told" & two=$!
inside feeds > "$d/news" & three=$!
code=0
inside window || code=$?
wait $one || code=$?
wait $two || code=$?
wait $three || code=$?
cat "$d/said" "$d/told" "$d/news"
inside smallnet > "$d/told" & two=$!
inside offer bus2 > "$d/said" & one=$!
inside passwords bus || code=$?
wait $one || code=$?
wait $two || code=$?
cat "$d/said" "$d/told"
exit $code
