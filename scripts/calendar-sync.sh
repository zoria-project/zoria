#!/bin/sh
# Read-only calendar subscriptions. URLs may contain private tokens. Keep them
# out of process arguments, exported settings, the status index and diagnostics.
set -eu
umask 077
dir=$1
action=$2
mkdir -p "$dir"
cd "$dir"
dir=$(pwd)
exec 9>.lock
flock -n 9 || exit 3
tmp=$(mktemp -d .stage.XXXXXXXX)
trap 'rm -rf -- "$tmp"' EXIT
export LC_ALL=C

valid() {
    # Reject error pages, truncated responses and mismatched component boundaries.
    awk '
        { sub(/\r$/, ""); line=toupper($0) }
        line == "" {next}
        /^[ \t]/ && depth {next}
        line ~ /^BEGIN:/ {
            if (done || (!depth && line!="BEGIN:VCALENDAR") || depth>32) exit 1
            stack[++depth]=substr(line,7); next
        }
        line ~ /^END:/ {
            if (!depth || stack[depth]!=substr(line,5)) exit 1
            if (--depth==0) done=1
            next
        }
        !depth || !index(line,":") {exit 1}
        END {if (!done || depth) exit 1}
    ' "$1"
}

fetch() {
    url=$1
    # curl receives exactly one quoted URL on stdin. Disable user curlrc and globbing.
    code=$(printf 'url = "%s"\n' "$url" | curl -q --config - --silent --globoff \
        --proto '=https' --proto-redir '=https' --location --max-redirs 3 \
        --connect-timeout 6 --max-time 20 --max-filesize 5242880 \
        --output "$tmp/data" --write-out '%{http_code}' 2>/dev/null) || return 1
    [ "$code" = 200 ] && [ -s "$tmp/data" ] && valid "$tmp/data" || return 1
    mv -f "$tmp/data" "$id.ics" || return 1
    rm -f "$id.failed"
}

status=0
case "$action" in
add)
    IFS= read -r url || exit 2
    case "$url" in
        webcal://*) url=https://${url#webcal://} ;;
        https://*) ;;
        *) exit 2 ;;
    esac
    case "$url" in *[[:space:][:cntrl:]]*|*'"'*|*'\'*) exit 2 ;; esac
    host=${url#https://}
    host=${host%%[/?#]*}
    case "$host" in ''|*[!a-zA-Z0-9.:-]*) exit 2 ;; esac
    id=$(printf %s "$url" | sha256sum | cut -c1-32)
    if [ ! -f "$id.url" ]; then
        set -- ./*.url
        [ "$#" -lt 12 ] || exit 4
    fi
    fetch "$url" || exit 5
    printf '%s\n%s\n' "$url" "$host" >"$tmp/url"
    mv "$tmp/url" "$id.url" ;;
remove)
    id=${3:-}
    case "$id" in ''|*[!a-f0-9]*) exit 2 ;; esac
    [ "${#id}" = 32 ] || exit 2
    rm -f -- "$id.url" "$id.ics" "$id.failed" ;;
sync)
    for file in *.url; do
        [ -f "$file" ] || continue
        id=${file%.url}
        IFS= read -r url <"$file" || continue
        if ! fetch "$url"; then
            : >"$id.failed"
            status=5
        fi
    done ;;
*) exit 2 ;;
esac

# A single atomic change notifies both the settings window and the main shell.
for file in *.url; do
    [ -f "$file" ] || continue
    id=${file%.url}
    failed=0
    [ ! -f "$id.failed" ] || failed=1
    printf '%s\t%s\t%s\t%s\n' "$id" "$(sed -n '2p' "$file")" "$(stat -c %Y "$id.ics")" "$failed"
done >"$tmp/index"
mv -f "$tmp/index" "$dir.index"
exit "$status"
