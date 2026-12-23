#!/bin/sh
# raven-sync.sh — RAVEN's drive (ROADMAP 27): folders kept the same on your own computers and your phone, over your
# own network. The syncing is Syncthing's (no file transfer or cryptography of ours); this script runs a copy of it
# that is RAVEN's alone and asks it through its REST interface on 127.0.0.1.
#
#   Its own copy   its keys, config and database live in $XDG_STATE_HOME/zoria/raven-sync (ZORIA_SYNC_HOME): a
#                  Syncthing you run yourself (~/.config/syncthing, ~/.local/state/syncthing) is never read or changed.
#   Your network   global discovery, relays and NAT traversal are off: computers are found on the local network only,
#                  and nothing goes through anyone else's server. Usage reports and crash reports are off.
#   Kept           a file deleted or replaced on another computer is kept in the folder's .stversions for 30 days.
#   Off            nothing runs and no port is open until `start`.
#
#   raven-sync.sh start | stop           run RAVEN's Syncthing in the background / stop it
#   raven-sync.sh id                     this computer's device id (what a phone scans as a QR code: `qr`)
#   raven-sync.sh qr                     the device id as a QR code, in text, for a terminal
#   raven-sync.sh state                  one JSON line: {running, id, devices:[…], folders:[…], offers:[…], asking:[…]}
#   raven-sync.sh pair ID NAME [ADDR]    know this computer or phone (ADDR, e.g. tcp://10.0.0.5:22000, else found
#                                        on the network)
#   raven-sync.sh forget ID              not any more
#   raven-sync.sh share PATH [ID…]       keep this folder on the drive, with these computers (more can be added)
#   raven-sync.sh with FOLDER ID…        share a folder on the drive with more computers
#   raven-sync.sh accept FOLDER DEVICE [PATH]   take a folder another computer offers (PATH: where; default
#                                        ~/RAVEN/LABEL, never into a folder that has files in it)
#   raven-sync.sh refuse FOLDER DEVICE   say no to an offer
#   raven-sync.sh unshare FOLDER         stop keeping a folder on the drive; its files stay where they are
#
# Every answer is one line: JSON for state, "ok …" or "error: …" for the rest; exit 1 on an error.
set -u

home=${ZORIA_SYNC_HOME:-${XDG_STATE_HOME:-$HOME/.local/state}/zoria/raven-sync}
listen=${ZORIA_SYNC_LISTEN:-default}                 # tests: tcp://127.0.0.1:PORT
announce=${ZORIA_SYNC_ANNOUNCE:-true}                # tests: false (two copies on the loopback know each other's address)
watch=${ZORIA_SYNC_WATCH_DELAY:-10}                  # seconds a change is gathered before it is sent (tests: 1)
pidfile=$home/pid

die() { echo "error: $*"; exit 1; }
command -v syncthing >/dev/null 2>&1 || die "Syncthing is not installed (pacman -S syncthing)"
command -v curl >/dev/null 2>&1 && command -v jq >/dev/null 2>&1 || die "curl and jq are needed"

running() { [ -f "$pidfile" ] && kill -0 "$(cat "$pidfile")" 2>/dev/null; }
key() { cat "$home/apikey" 2>/dev/null; }
port() { cat "$home/port" 2>/dev/null; }
# the REST interface: api METHOD PATH [JSON]
api() {
    if [ $# -ge 3 ]; then
        printf 'X-API-Key: %s\n' "$(key)" | curl -sS --fail-with-body -m 15 -X "$1" -H @- -H "Content-Type: application/json" --data-binary "$3" "http://127.0.0.1:$(port)$2"
    else
        printf 'X-API-Key: %s\n' "$(key)" | curl -sS --fail-with-body -m 15 -X "$1" -H @- "http://127.0.0.1:$(port)$2"
    fi
}
need() { running || die "RAVEN's drive is off"; }
free_port() {   # a port nothing listens on, from a range of our own
    p=$(( 41000 + $(od -An -N2 -tu2 /dev/urandom | tr -d ' ') % 20000 ))
    while ss -Hltn "sport = :$p" 2>/dev/null | grep -q .; do p=$((p + 1)); done
    echo "$p"
}
valid_id() { printf '%s' "$1" | grep -Eq '^[A-Z2-7]{7}(-[A-Z2-7]{7}){7}$'; }

case "${1:-}" in
    start)
        running && { echo "ok running"; exit 0; }
        mkdir -p "$home" && chmod 700 "$home"
        if [ ! -f "$home/config.xml" ]; then
            STNODEFAULTFOLDER=1 syncthing generate --home "$home" --no-port-probing >/dev/null 2>&1 || die "Syncthing could not make its keys"
        fi
        [ -s "$home/apikey" ] || { (umask 077; od -An -N24 -tx1 /dev/urandom | tr -d ' \n' > "$home/apikey"); }
        port=$(free_port); echo "$port" > "$home/port"
        STNODEFAULTFOLDER=1 setsid syncthing serve --home "$home" --no-browser --no-restart --no-upgrade \
            --gui-address="127.0.0.1:$port" --gui-apikey="$(key)" --log-file="$home/syncthing.log" --log-max-old-files=1 \
            >/dev/null 2>&1 < /dev/null &
        echo $! > "$pidfile"
        i=0
        until api GET /rest/system/ping >/dev/null 2>&1; do
            i=$((i + 1)); [ $i -gt 150 ] && { kill "$(cat "$pidfile")" 2>/dev/null; rm -f "$pidfile"; die "Syncthing did not start (see $home/syncthing.log)"; }
            running || { rm -f "$pidfile"; die "Syncthing stopped at once (see $home/syncthing.log)"; }
            sleep 0.1
        done
        # your network only, every time (a hand-edited config cannot open it to the world)
        opts=$(jq -nc --arg l "$listen" --argjson a "$announce" '{listenAddresses: [$l], globalAnnounceEnabled: false, relaysEnabled: false,
              natEnabled: false, localAnnounceEnabled: $a, urAccepted: -1, crashReportingEnabled: false, autoUpgradeIntervalH: 0,
              startBrowser: false}')
        api PATCH /rest/config/options "$opts" >/dev/null || die "Syncthing would not take its settings"
        echo "ok started" ;;
    stop)
        if running; then
            api POST /rest/system/shutdown >/dev/null 2>&1 || kill "$(cat "$pidfile")" 2>/dev/null
            i=0; while running && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
            running && kill "$(cat "$pidfile")" 2>/dev/null
        fi
        rm -f "$pidfile"
        echo "ok stopped" ;;
    id)
        if running; then api GET /rest/system/status | jq -r .myID
        elif [ -f "$home/cert.pem" ]; then syncthing device-id --home "$home" 2>/dev/null || die "no id"
        else die "RAVEN's drive has never been on"; fi ;;
    qr)
        id=$("$0" id) || { echo "$id"; exit 1; }
        command -v qrencode >/dev/null 2>&1 || die "qrencode is not installed"
        qrencode -t UTF8 "$id" ;;
    state)
        if ! running; then echo '{"running":false}'; exit 0; fi
        me=$(api GET /rest/system/status | jq -r .myID) || die "Syncthing does not answer"
        config=$(api GET /rest/config) || die "Syncthing does not answer"
        conns=$(api GET /rest/system/connections)
        offers=$(api GET /rest/cluster/pending/folders || echo '{}')
        asking=$(api GET /rest/cluster/pending/devices || echo '{}')
        folders='[]'
        for f in $(printf '%s' "$config" | jq -r '.folders[].id'); do
            st=$(api GET "/rest/db/status?folder=$(printf '%s' "$f" | jq -sRr @uri)" || echo '{}')
            conflicts=$(printf '%s' "$config" | jq -r --arg f "$f" '.folders[] | select(.id == $f) | .path' | {
                read -r path; find "$path" -path "$path/.stversions" -prune -o -name '*.sync-conflict-*' -print 2>/dev/null | wc -l; })
            folders=$(jq -nc --argjson all "$folders" --argjson c "$config" --argjson s "$st" --arg f "$f" --argjson n "$conflicts" --arg me "$me" '
                ($c.folders[] | select(.id == $f)) as $x |
                $all + [{id: $f, label: $x.label, path: $x.path, paused: $x.paused,
                         state: ($s.state // "unknown"), need: ($s.needBytes // 0), total: ($s.globalBytes // 0),
                         done: (if ($s.globalBytes // 0) > 0 then (100 * (($s.globalBytes - ($s.needBytes // 0)) / $s.globalBytes) | floor) else 100 end),
                         error: ($s.error // ""), conflicts: $n,
                         devices: [$x.devices[].deviceID | select(. != $me)]}]')
        done
        jq -nc --arg me "$me" --argjson c "$config" --argjson k "$conns" --argjson folders "$folders" --argjson o "$offers" --argjson a "$asking" '
            {running: true, id: $me,
             devices: [$c.devices[] | select(.deviceID != $me) | {id: .deviceID, name: .name,
                       connected: ($k.connections[.deviceID].connected // false), address: ($k.connections[.deviceID].address // "")}],
             folders: $folders,
             offers: [$o | to_entries[] | .key as $fid | .value.offeredBy | to_entries[] |
                      {folder: $fid, device: .key, label: .value.label, at: .value.time}],
             asking: [$a | to_entries[] | {id: .key, name: .value.name, address: .value.address}]}' ;;
    pair)
        need
        [ $# -ge 3 ] || die "usage: raven-sync.sh pair ID NAME [ADDRESS]"
        valid_id "$2" || die "not a device id: $2"
        addr=${4:-dynamic}
        api PUT "/rest/config/devices/$2" "$(jq -nc --arg id "$2" --arg n "$3" --arg a "$addr" '{deviceID: $id, name: $n, addresses: [$a], autoAcceptFolders: false}')" >/dev/null \
            || die "Syncthing would not take the device"
        api DELETE "/rest/cluster/pending/devices?device=$2" >/dev/null 2>&1
        echo "ok paired $3" ;;
    forget)
        need
        [ $# -ge 2 ] || die "usage: raven-sync.sh forget ID"
        api DELETE "/rest/config/devices/$2" >/dev/null || die "no such device"
        echo "ok forgot" ;;
    share)
        need
        [ $# -ge 2 ] || die "usage: raven-sync.sh share PATH [ID…]"
        path=$(realpath -- "$2" 2>/dev/null) && [ -d "$path" ] || die "not a folder: $2"
        [ "$path" = "$HOME" ] || [ "$path" = / ] && die "not your whole home or the whole disk: share a folder in it"
        shift 2
        me=$(api GET /rest/system/status | jq -r .myID)
        exists=$(api GET /rest/config/folders | jq -r --arg p "$path" '.[] | select(.path == $p) | .id')
        [ -n "$exists" ] && die "already on the drive: $exists"
        fid=$(od -An -N5 -tx1 /dev/urandom | tr -d ' \n' | sed 's/^\(.....\)/\1-/')
        devs=$(jq -nc --arg me "$me" '[{deviceID: $me}]')
        for d in "$@"; do valid_id "$d" || die "not a device id: $d"; devs=$(jq -nc --argjson all "$devs" --arg d "$d" '$all + [{deviceID: $d}]'); done
        body=$(jq -nc --argjson w "$watch" --arg id "$fid" --arg l "$(basename -- "$path")" --arg p "$path" --argjson d "$devs" '{id: $id, label: $l, path: $p, type: "sendreceive",
               devices: $d, rescanIntervalS: 3600, fsWatcherEnabled: true, fsWatcherDelayS: $w, versioning: {type: "trashcan", params: {cleanoutDays: "30"}}}')
        api PUT "/rest/config/folders/$fid" "$body" >/dev/null || die "Syncthing would not take the folder"
        echo "ok shared $fid" ;;
    with)
        need
        [ $# -ge 3 ] || die "usage: raven-sync.sh with FOLDER ID…"
        fid=$2; shift 2
        folder=$(api GET "/rest/config/folders/$fid") || die "no such folder on the drive: $fid"
        for d in "$@"; do
            valid_id "$d" || die "not a device id: $d"
            folder=$(printf '%s' "$folder" | jq -c --arg d "$d" 'if any(.devices[]; .deviceID == $d) then . else .devices += [{deviceID: $d}] end')
        done
        api PUT "/rest/config/folders/$fid" "$folder" >/dev/null || die "Syncthing would not take it"
        echo "ok shared $fid" ;;
    accept)
        need
        [ $# -ge 3 ] || die "usage: raven-sync.sh accept FOLDER DEVICE [PATH]"
        fid=$2 dev=$3
        label=$(api GET /rest/cluster/pending/folders | jq -r --arg f "$fid" --arg d "$dev" '.[$f].offeredBy[$d].label // empty')
        [ -n "$label" ] || die "no such offer"
        safe=$(printf '%s' "$label" | tr '/' '_' | sed 's/^\.*//')
        [ -n "$safe" ] || safe=$fid
        path=${4:-$HOME/RAVEN/$safe}
        case $path in /*) ;; *) die "a full path, please: $path" ;; esac
        if [ -d "$path" ] && [ -n "$(ls -A -- "$path" 2>/dev/null)" ]; then die "$path has files in it already: choose another folder"; fi
        mkdir -p -- "$path" || die "cannot make $path"
        me=$(api GET /rest/system/status | jq -r .myID)
        body=$(jq -nc --argjson w "$watch" --arg id "$fid" --arg l "$label" --arg p "$path" --arg me "$me" --arg d "$dev" '{id: $id, label: $l, path: $p, type: "sendreceive",
               devices: [{deviceID: $me}, {deviceID: $d}], rescanIntervalS: 3600, fsWatcherEnabled: true, fsWatcherDelayS: $w,
               versioning: {type: "trashcan", params: {cleanoutDays: "30"}}}')
        api PUT "/rest/config/folders/$fid" "$body" >/dev/null || die "Syncthing would not take the folder"
        echo "ok accepted $fid $path" ;;
    refuse)
        need
        [ $# -ge 3 ] || die "usage: raven-sync.sh refuse FOLDER DEVICE"
        # remembered as refused by that device's entry, so the offer does not come back each time it connects
        label=$(api GET /rest/cluster/pending/folders | jq -r --arg f "$2" --arg d "$3" '.[$f].offeredBy[$d].label // empty')
        [ -n "$label" ] || die "no such offer"
        device=$(api GET "/rest/config/devices/$3") || die "no such device"
        device=$(printf '%s' "$device" | jq -c --arg f "$2" --arg l "$label" --arg t "$(date -u +%Y-%m-%dT%H:%M:%SZ)" \
                 '.ignoredFolders = ((.ignoredFolders // []) + [{id: $f, label: $l, time: $t}])')
        api PUT "/rest/config/devices/$3" "$device" >/dev/null || die "Syncthing would not take it"
        api DELETE "/rest/cluster/pending/folders?folder=$2&device=$3" >/dev/null 2>&1
        echo "ok refused" ;;
    unshare)
        need
        [ $# -ge 2 ] || die "usage: raven-sync.sh unshare FOLDER"
        api DELETE "/rest/config/folders/$2" >/dev/null || die "no such folder on the drive: $2"
        echo "ok unshared $2" ;;
    *) echo "usage: raven-sync.sh start|stop|id|qr|state|pair|forget|share|with|accept|refuse|unshare" >&2; exit 2 ;;
esac
