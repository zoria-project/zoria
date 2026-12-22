#!/bin/sh
# test_trawl.sh — TRAWL on its own, offscreen, with a home of its own: it starts, a second call opens a page in the
# running one (the local socket), and what it keeps lands in ~/.config/trawl and ~/.local/share/trawl.
set -eu
cd "$(dirname "$0")/.."
sh build.sh >/dev/null
d=$(mktemp -d)
trap 'kill "$pid" 2>/dev/null || true; rm -rf "$d"' EXIT
export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic HOME="$d" XDG_RUNTIME_DIR="$d" \
       XDG_CONFIG_HOME="$d/config" XDG_DATA_HOME="$d/data" XDG_CACHE_HOME="$d/cache" XDG_STATE_HOME="$d/state" \
       QTWEBENGINE_CHROMIUM_FLAGS="--disable-gpu" DBUS_SESSION_BUS_ADDRESS=unix:path="$d/no-bus"
fail=0
ok() { echo "ok    $1"; }
bad() { echo "FAIL  $1"; fail=1; }
mkdir -p "$d/config/trawl"
echo '{"search":"http://127.0.0.1:65009/?q=%s","lists":[]}' > "$d/config/trawl/settings.json"      # a search leads nowhere outside
TRAWL_SELFTEST=15000 bin/trawl >"$d/log" 2>&1 &
pid=$!
i=0; until [ -S "$d/trawl.sock" ] || [ $i -ge 80 ]; do sleep 0.1; i=$((i + 1)); done
sleep 2
bin/trawl --open "data:text/html,<title>hello</title>hello" && ok "a second call hands the page to the running one" || bad "the second call"
sleep 2
[ ! -e /tmp/trawl ] || [ ! /tmp/trawl -nt "$d" ] && ok "its socket is in the session's own folder, not in /tmp" || bad "a socket in /tmp"
[ "$(bin/trawl --find hello | grep -o '"kind":"tab"' | wc -l)" = 1 ] && ok "--find: the running one knows its open tab" || bad "--find: $(bin/trawl --find hello)"
bin/trawl --go "data:text/html,<title>hello</title>hello"
sleep 1
[ "$(bin/trawl --find hello | grep -o '"kind":"tab"' | wc -l)" = 1 ] && ok "--go: the open tab is gone to, not opened again" || bad "--go opened it again"
bin/trawl --search node.js; bin/trawl --search --private "a & b"
sleep 1
bin/trawl --find node.js | grep -q '65009/?q=node.js"' && ok "--search: a word that looks like an address is searched for" || bad "--search: $(bin/trawl --find node.js)"
bin/trawl --find private | grep -q '65009/?q=--private+a+%26+b"' && ok "and words that look like a command" || bad "--search: $(bin/trawl --find private)"
# an earlier TRAWL has no such socket: the files are read, and the running one is left alone
mv "$d/trawl.find.sock" "$d/kept.sock"
[ "$(bin/trawl --find "strange words" | grep -c '"found":\[\]')" = 1 ] && ok "--find beside an earlier TRAWL: an empty answer" || bad "--find beside an earlier TRAWL"
mv "$d/kept.sock" "$d/trawl.find.sock"
bin/trawl --find "" | grep -q '"found":\[\]' && [ "$(bin/trawl --find strange | grep -c '"kind"')" = 0 ] && ok "and no tab was opened with the words" || bad "the words became a tab"
mkdir "$d/other"
timeout 5 env XDG_RUNTIME_DIR="$d/other" TRAWL_SELFTEST=1500 HOME="$d/other" XDG_CONFIG_HOME="$d/other" XDG_DATA_HOME="$d/other" XDG_CACHE_HOME="$d/other" \
    bin/trawl --open "data:text/html,<title>astray</title>" >/dev/null 2>&1 || true
[ -f "$d/other/trawl/state.json" ] && ok "another session gets a TRAWL of its own" || bad "another session was sent to this one"
bin/trawl --help | grep -q -- "--open ADDRESS" && ok "--help is answered in words" || bad "--help"
bin/trawl --nonsense 2>/dev/null && bad "an unknown option passed" || ok "an unknown option is refused"
bin/trawl --hide && ok "--hide reaches it" || bad "--hide"
sleep 1
[ -f "$d/config/trawl/state.json" ] && ok "its state is in ~/.config/trawl" || bad "no ~/.config/trawl/state.json"
grep -q "hello" "$d/config/trawl/state.json" 2>/dev/null && ok "with the page that was opened" || bad "the opened page is not in the state ($(cat "$d/config/trawl/state.json" 2>/dev/null))"
grep -q "astray" "$d/config/trawl/state.json" && bad "a page from another session is in here" || ok "and nothing from the other session"
[ -d "$d/data/trawl" ] && ok "its web profile is in ~/.local/share/trawl" || bad "no ~/.local/share/trawl"
[ ! -e "$d/config/dragnet" ] && [ ! -e "$d/data/dragnet" ] && ok "nothing under ZORIA's dragnet name" || bad "a dragnet folder was made"
wait "$pid" 2>/dev/null || true
echo "https://burrow.example/ The burrow" > "$d/config/trawl/bookmarks.txt"
echo '{"https://warren.example/":["The warren",9,1797900000]}' > "$d/data/trawl/history.json"
bin/trawl --find burrow | grep -q '"kind":"bookmark"' && ok "--find: with none running the bookmarks are read" || bad "--find without a running one"
bin/trawl --find warren | grep -q '"found":\[\]' && ok "and a page that is only in the history does not come out" || bad "--find told of the history"
[ ! -S "$d/trawl.find.sock" ] && ok "and no socket is left behind" || bad "a socket was left"
[ "$fail" = 0 ] && echo "TRAWL passed" || { tail -20 "$d/log"; exit 1; }
