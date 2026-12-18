#!/usr/bin/env python3
"""CART's pictures, videos and music: the newest files in your Pictures or Videos folder (three levels down, hidden ones left
out), with the thumbnail a file manager already made of each, when there is one (freedesktop thumbnail cache).

    files.py pictures|videos      prints one JSON list: [{ path, name, when, thumb }]   (newest first, 48 at most)
    files.py music                [{ path, name, album, when, thumb }]   (in folder order, an album's tracks together; 500 at most)
    files.py search WORDS         [{ path, name, kind, when, thumb }]   (CART's search, Open work 7.7: every file whose
                                  name holds all the words, in Pictures, Videos, Music, Documents, Downloads and Desktop,
                                  four levels down; names that start with the first word first, then the newest; 30 at most.
                                  $REVISH_CART_SEARCH_DIRS, folders split by ":", replaces the list. kind: picture, video,
                                  music or file)

A video without a thumbnail gets one later from thumbs.py, which CART starts in the background.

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
    h = hashlib.md5(("file://" + quote(os.path.abspath(str(path)))).encode()).hexdigest()
    for size in ("x-large", "large", "normal"):
        t = cache / size / (h + ".png")
        if t.is_file():
            return str(t)
    return ""


def kind_of(p):
    ext = p.suffix.lower()
    for k, word in (("pictures", "picture"), ("videos", "video"), ("music", "music")):
        if ext in KINDS[k][3]:
            return word
    return "file"


def search_dirs():
    env = os.environ.get("REVISH_CART_SEARCH_DIRS", "")
    if env:
        return [Path(d).expanduser() for d in env.split(":") if d]
    home = Path.home()
    out = [folder(k) for k in ("pictures", "videos", "music")]
    for xdg, fallback in (("DOCUMENTS", "Documents"), ("DOWNLOAD", "Downloads"), ("DESKTOP", "Desktop")):
        try:
            d = subprocess.run(["xdg-user-dir", xdg], capture_output=True, text=True, timeout=3).stdout.strip()
        except (OSError, subprocess.TimeoutExpired):
            d = ""
        out.append(Path(d) if d and Path(d) != home else home / fallback)
    seen, uniq = set(), []
    for d in out:
        if d not in seen and d.is_dir():
            seen.add(d)
            uniq.append(d)
    return uniq


def search(words, cache, limit=30, budget=4.0):
    """Every file whose name holds all the words (no case), at most four levels under each folder; it stops looking
    after `budget` seconds or 50 000 names, so a huge folder never keeps CART waiting."""
    import time
    words = [w for w in words.lower().split() if w]
    if not words:
        return []
    t0, seen, hits, looked = time.monotonic(), set(), [], 0
    for base in search_dirs():
        for root, dirs, files in os.walk(base):
            depth = len(Path(root).relative_to(base).parts)
            dirs[:] = sorted(d for d in dirs if not d.startswith(".")) if depth < 4 else []
            for f in files:
                looked += 1
                low = f.lower()
                if f.startswith(".") or not all(w in low for w in words):
                    continue
                p = Path(root) / f
                if p in seen:
                    continue
                seen.add(p)
                try:
                    hits.append((not low.startswith(words[0]), -p.stat().st_mtime, p))
                except OSError:
                    pass
            if looked > 50000 or time.monotonic() - t0 > budget:
                break
    hits.sort(key=lambda x: (x[0], x[1]))
    out = []
    for _, neg, p in hits[:limit]:
        k = kind_of(p)
        out.append({"path": str(p), "name": p.name, "kind": k, "when": int(-neg),
                    "thumb": str(p) if k == "picture" else thumb(p, cache) if k == "video" else ""})
    return out


def main():
    kind = sys.argv[1] if len(sys.argv) > 1 else ""
    if kind == "search":
        cache = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "thumbnails"
        print(json.dumps(search(" ".join(sys.argv[2:]), cache)))
        return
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
