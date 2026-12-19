#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
# INDEX is a project of its own (scripts/vendor-index.sh): the source the build takes
i=${INDEX_SRC:-}
[ -n "$i" ] || { if [ -f "$HOME/Projects/index/src/index.cpp" ]; then i="$HOME/Projects/index"; else i=vendor/index; fi; }
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export HOME="$d" XDG_RUNTIME_DIR="$d" XDG_CONFIG_HOME="$d/config" XDG_CACHE_HOME="$d/cache" XDG_DATA_HOME="$d/data"
export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic QT_FORCE_STDERR_LOGGING=1
export ZORIA_FILES_ROOT="$d/test shell" PATH="$d:$PATH" DBUS_SESSION_BUS_ADDRESS="unix:path=$d/bus"
mkdir "$ZORIA_FILES_ROOT"
cat >"$d/qs" <<'SH'
#!/bin/sh
printf '%s\n' "$@" >> "$HOME/sent"
echo ready
SH
chmod +x "$d/qs"
# shellcheck disable=SC2046
"${CXX:-c++}" -std=c++17 -fPIC -DINDEX_ZORIA -I"$i/src" tests/files_siphon.cpp -o "$d/probe" $(pkg-config --cflags --libs Qt6Widgets Qt6Test)
timeout 20 "$d/probe"
