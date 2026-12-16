#!/usr/bin/env python3
"""CART's "up next": what an MPRIS player says it will play, from its TrackList interface (when it has one).

    queue.py BUS_NAME      prints one JSON object: { "has": bool, "current": trackid, "tracks": [{ id, title, artist, length }] }

Read only, on the session bus, through busctl. A player without a track list answers { "has": false, "tracks": [] }.
"""
import json
import subprocess
import sys

PATH, TL = "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.TrackList"


def busctl(*args):
    r = subprocess.run(["busctl", "--user", "--json=short", "--timeout=2", *args], capture_output=True, text=True)
    if r.returncode != 0 or not r.stdout.strip():
        return None
    try:
        return json.loads(r.stdout)
    except ValueError:
        return None


def val(v):
    while isinstance(v, dict) and "data" in v:
        v = v["data"]
    return v


def main():
    out = {"has": False, "current": "", "tracks": []}
    bus = sys.argv[1] if len(sys.argv) > 1 else ""
    if not bus:
        print(json.dumps(out))
        return
    has = busctl("get-property", bus, PATH, "org.mpris.MediaPlayer2", "HasTrackList")
    ids = busctl("get-property", bus, PATH, TL, "Tracks") if has and val(has) else None
    ids = val(ids) if ids else None
    if not isinstance(ids, list):
        print(json.dumps(out))
        return
    out["has"] = True
    meta = busctl("call", bus, PATH, TL, "GetTracksMetadata", "ao", str(len(ids)), *ids) if ids else None
    rows = val(meta) or []
    if rows and isinstance(rows[0], list) and rows and len(rows) == 1 and isinstance(rows[0], list) and (not rows[0] or isinstance(rows[0][0], dict)):
        rows = rows[0]
    cur = busctl("get-property", bus, PATH, "org.mpris.MediaPlayer2.Player", "Metadata")
    cur = val(cur) or {}
    out["current"] = str(val(cur.get("mpris:trackid", "")) or "") if isinstance(cur, dict) else ""
    for m in rows[:60]:
        if not isinstance(m, dict):
            continue
        artist = val(m.get("xesam:artist", ""))
        out["tracks"].append({"id": str(val(m.get("mpris:trackid", "")) or ""),
                              "title": str(val(m.get("xesam:title", "")) or ""),
                              "artist": ", ".join(artist) if isinstance(artist, list) else str(artist or ""),
                              "length": int(val(m.get("mpris:length", 0)) or 0) // 1_000_000})
    print(json.dumps(out))


if __name__ == "__main__":
    main()
