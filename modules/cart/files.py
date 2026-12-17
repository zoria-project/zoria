#!/usr/bin/env python3
"""CART's pictures, videos and music: the newest files in your Pictures or Videos folder (three levels down, hidden ones left
out), with the thumbnail a file manager already made of each, when there is one (freedesktop thumbnail cache).

    files.py pictures|videos      prints one JSON list: [{ path, name, when, thumb }]   (newest first, 48 at most)
    files.py music                [{ path, name, album, when, thumb }]   (in folder order, an album's tracks together; 500 at most)

The folder is $REVISH_CART_PICTURES / $REVISH_CART_VIDEOS / $REVISH_CART_MUSIC, else xdg-user-dir's, else ~/Pictures / ~/Videos. Read only.
"""
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path
from urllib.parse import quote

KINDS = {
    "pictures": ("REVISH_CART_PICTURES", "PICTURES", "Pictures", {".jpg", ".jpeg", ".png", ".webp", ".gif", ".bmp"}),
    "videos": ("REVISH_CART_VIDEOS", "VIDEOS", "Videos", {".mkv", ".mp4", ".webm", ".avi", ".mov", ".m4v"}),
    "music": ("REVISH_CART_MUSIC", "MUSIC", "Music", {".mp3", ".flac", ".ogg", ".opus", ".m4a", ".wav", ".aac"}),
}


def folder(kind):
    env, xdg, fallback, _ = KINDS[kind]
    home = Path.home()
    d = os.environ.get(env, "")
    if not d:
        try:
            d = subprocess.run(["xdg-user-dir", xdg], capture_output=True, text=True, timeout=3).stdout.strip()
        except (OSError, subprocess.TimeoutExpired):
            d = ""
    if not d or Path(d) == home:
        d = str(home / fallback)
    return Path(d)


def thumb(path, cache):
    h = hashlib.md5(("file://" + quote(str(path))).encode()).hexdigest()
    for size in ("x-large", "large", "normal"):
        t = cache / size / (h + ".png")
        if t.is_file():
            return str(t)
    return ""


def main():
    kind = sys.argv[1] if len(sys.argv) > 1 else ""
    if kind not in KINDS:
        print("[]")
        return
    base, exts = folder(kind), KINDS[kind][3]
    cache = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "thumbnails"
    found = []
    if base.is_dir():
        for root, dirs, files in os.walk(base):
            depth = len(Path(root).relative_to(base).parts)
            dirs[:] = [d for d in dirs if not d.startswith(".")] if depth < 2 else []
            for f in files:
                p = Path(root) / f
                if f.startswith(".") or p.suffix.lower() not in exts:
                    continue
                try:
                    found.append((p.stat().st_mtime, p))
                except OSError:
                    pass
    if kind == "music":
        found.sort(key=lambda x: str(x[1]).lower())
        out = [{"path": str(p), "name": p.stem, "album": p.parent.name if p.parent != base else "", "when": int(t), "thumb": ""}
               for t, p in found[:500]]
    else:
        found.sort(key=lambda x: -x[0])
        out = [{"path": str(p), "name": p.stem, "when": int(t), "thumb": thumb(p, cache) if kind == "videos" else ""} for t, p in found[:48]]
    print(json.dumps(out))


if __name__ == "__main__":
    main()
