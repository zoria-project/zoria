#!/usr/bin/env python3
"""CART's look at the Steam library: every installed game in every library folder, with when it was last played and
the pictures Steam keeps in its own cache. Read only; nothing is started or changed.

    steam.py [STEAM_ROOT]      prints one JSON list: [{ appid, name, last, tall, wide }]   (most recently played first)

STEAM_ROOT defaults to $REVISH_CART_STEAM, then ~/.local/share/Steam, ~/.steam/steam and the Flatpak's folder.
"""
import json
import os
import re
import sys
from pathlib import Path

TOKEN = re.compile(r'"((?:[^"\\]|\\.)*)"|([{}])')


def vdf(text):
    """Valve's KeyValues text as nested dicts (keys lower-cased; the last of a repeated key wins)."""
    root, stack, key = {}, [], None
    cur = root
    for m in TOKEN.finditer(text):
        s, brace = m.group(1), m.group(2)
        if brace == "{":
            new = {}
            cur[(key or "").lower()] = new
            stack.append(cur)
            cur, key = new, None
        elif brace == "}":
            cur = stack.pop() if stack else root
            key = None
        elif key is None:
            key = s
        else:
            cur[key.lower()] = s
            key = None
    return root


def read(p):
    try:
        return Path(p).read_text(errors="replace")
    except OSError:
        return ""


def steam_root(arg):
    for c in [arg, os.environ.get("REVISH_CART_STEAM"), "~/.local/share/Steam", "~/.steam/steam",
              "~/.var/app/com.valvesoftware.Steam/.local/share/Steam"]:
        if c and (Path(c).expanduser() / "steamapps").is_dir():
            return Path(c).expanduser()
    return None


def last_played(root):
    """appid -> epoch seconds, from every user's localconfig.vdf (the manifests' own LastPlayed is often 0)."""
    out = {}
    for f in (root / "userdata").glob("*/config/localconfig.vdf"):
        apps = vdf(read(f)).get("userlocalconfigstore", {}).get("software", {}).get("valve", {}).get("steam", {}).get("apps", {})
        for appid, v in apps.items():
            if isinstance(v, dict):
                try:
                    out[appid] = max(out.get(appid, 0), int(v.get("lastplayed", "0") or 0))
                except ValueError:
                    pass
    return out


def picture(cache, appid, names):
    d = cache / appid
    for n in names:
        if (d / n).is_file():
            return str(d / n)
        hit = next(iter(sorted(d.glob("*/" + n))), None) if d.is_dir() else None
        if hit:
            return str(hit)
    for n in names:                                   # the older flat cache: 1234_header.jpg
        stem, ext = n.rsplit(".", 1)
        if (cache / f"{appid}_{stem}.{ext}").is_file():
            return str(cache / f"{appid}_{stem}.{ext}")
    return ""


SKIP = re.compile(r"^(Steamworks Common Redistributables|Steam Linux Runtime.*|Proton.*|Steam ?VR.*)$", re.I)


def main():
    root = steam_root(sys.argv[1] if len(sys.argv) > 1 else None)
    if not root:
        print("[]")
        return
    folders = [root]
    lib = vdf(read(root / "steamapps/libraryfolders.vdf")).get("libraryfolders", {})
    for v in lib.values():
        if isinstance(v, dict) and v.get("path") and Path(v["path"]) not in folders:
            folders.append(Path(v["path"]))
    played = last_played(root)
    cache = root / "appcache/librarycache"
    games, seen = [], set()
    for folder in folders:
        for acf in sorted((folder / "steamapps").glob("appmanifest_*.acf")):
            st = vdf(read(acf)).get("appstate", {})
            appid, name = st.get("appid", ""), st.get("name", "")
            if not appid or not name or appid in seen or SKIP.match(name):
                continue
            seen.add(appid)
            try:
                last = max(int(st.get("lastplayed", "0") or 0), played.get(appid, 0))
            except ValueError:
                last = played.get(appid, 0)
            games.append({"appid": appid, "name": name, "last": last,
                          "tall": picture(cache, appid, ["library_600x900.jpg", "library_capsule.jpg"]),
                          "wide": picture(cache, appid, ["header.jpg", "library_hero.jpg"])})
    games.sort(key=lambda g: (-g["last"], g["name"].lower()))
    print(json.dumps(games))


if __name__ == "__main__":
    main()
