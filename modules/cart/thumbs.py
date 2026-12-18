#!/usr/bin/env python3
"""CART's video thumbnails (Open work 7.7): a picture for each video that has none yet, made in the background and
written where every file manager looks for it, the freedesktop thumbnail cache.

    thumbs.py PATH...      one JSON line a video, as each is done: { path, thumb } or { path, fail: true }

    ~/.cache/thumbnails/large/MD5.png            256 px at most; MD5 of the file's URI (file:///home/…, quoted);
                                                 PNG with the tEXt keys Thumb::URI and Thumb::MTime (the spec's own)
    ~/.cache/thumbnails/fail/revish-cart/MD5.png a video that could not be read (an empty file): not tried again
                                                 until it changes

Made with ffmpegthumbnailer when it is installed, else with ffmpeg (a frame a tenth of the way in). Runs at a low
priority, one video at a time; the shell reads the lines as they come and never waits for it.
"""
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path
from urllib.parse import quote

SIZE = 256


def cache_dir():
    return Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "thumbnails"


def uri(path):
    return "file://" + quote(os.path.abspath(str(path)))


def name(path):
    return hashlib.md5(uri(path).encode()).hexdigest() + ".png"


def existing(path, cache):
    n = name(path)
    for size in ("x-large", "large", "normal"):
        if (cache / size / n).is_file():
            return str(cache / size / n)
    return ""


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)


def tag_png(data, keys):
    """The PNG with our tEXt keys right after IHDR (and any older Thumb:: keys left out)."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    out, i, done = [data[:8]], 8, False
    while i + 8 <= len(data):
        n, kind = struct.unpack(">I", data[i:i + 4])[0], data[i + 4:i + 8]
        body = data[i + 8:i + 8 + n]
        whole = data[i:i + 12 + n]
        i += 12 + n
        if kind == b"tEXt" and body.split(b"\0", 1)[0].startswith(b"Thumb::"):
            continue
        out.append(whole)
        if kind == b"IHDR" and not done:
            done = True
            for k, v in keys:
                out.append(chunk(b"tEXt", k.encode("latin-1") + b"\0" + v.encode("latin-1", "replace")))
    return b"".join(out)


def text_keys(data):
    """{key: value} of a PNG's tEXt chunks (the tests read the keys back with it)."""
    keys, i = {}, 8
    while i + 8 <= len(data):
        n, kind = struct.unpack(">I", data[i:i + 4])[0], data[i + 4:i + 8]
        if kind == b"tEXt":
            k, _, v = data[i + 8:i + 8 + n].partition(b"\0")
            keys[k.decode("latin-1")] = v.decode("latin-1")
        i += 12 + n
    return keys


def duration(path):
    if not shutil.which("ffprobe"):
        return 0.0
    try:
        r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "default=nw=1:nk=1", str(path)],
                           capture_output=True, text=True, timeout=20)
        return float(r.stdout.strip() or 0)
    except (OSError, ValueError, subprocess.TimeoutExpired):
        return 0.0


def grab(path, out):
    """One frame of the video as a PNG of at most SIZE px into `out`; True when it worked."""
    tool = os.environ.get("REVISH_CART_THUMBNAILER", "")             # tests: "ffmpeg" to try the fallback
    if tool != "ffmpeg" and shutil.which("ffmpegthumbnailer"):
        try:
            r = subprocess.run(["ffmpegthumbnailer", "-i", str(path), "-o", str(out), "-s", str(SIZE), "-c", "png", "-t", "10%"],
                               capture_output=True, timeout=60)
            if r.returncode == 0 and out.is_file() and out.stat().st_size > 0:
                return True
        except (OSError, subprocess.TimeoutExpired):
            pass
    if not shutil.which("ffmpeg"):
        return False
    d = duration(path)
    for at in ([min(d * 0.1, 30.0)] if d > 0 else [3.0]) + [0.0]:
        try:
            r = subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-ss", f"{at:.2f}", "-i", str(path), "-frames:v", "1",
                                "-vf", f"scale={SIZE}:{SIZE}:force_original_aspect_ratio=decrease", "-f", "image2", "-c:v", "png", str(out)],
                               capture_output=True, timeout=60)
        except (OSError, subprocess.TimeoutExpired):
            continue
        if r.returncode == 0 and out.is_file() and out.stat().st_size > 0:
            return True
    return False


def write(target, data):
    target.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    fd, tmp = tempfile.mkstemp(dir=target.parent, prefix=".cart-", suffix=".png")
    with os.fdopen(fd, "wb") as f:
        f.write(data)
    os.chmod(tmp, 0o600)
    os.replace(tmp, target)


def make(path, cache):
    """The thumbnail of one video: (thumb path, failed?)."""
    p = Path(path)
    try:
        mtime = str(int(p.stat().st_mtime))
    except OSError:
        return "", True
    have = existing(p, cache)
    if have:
        return have, False
    fail = cache / "fail/revish-cart" / name(p)
    if fail.is_file():
        try:
            if text_keys(fail.read_bytes()).get("Thumb::MTime") == mtime:
                return "", True
        except OSError:
            pass
    keys = [("Thumb::URI", uri(p)), ("Thumb::MTime", mtime), ("Software", "revish CART")]
    with tempfile.TemporaryDirectory(prefix="revish-thumb-") as tmp:
        out = Path(tmp) / "t.png"
        if grab(p, out):
            try:
                target = cache / "large" / name(p)
                write(target, tag_png(out.read_bytes(), keys))
                return str(target), False
            except (OSError, ValueError):
                pass
    # the spec's record of a failure: a 1x1 PNG with the same keys, so the next look skips this file until it changes
    blank = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0)) \
        + chunk(b"IDAT", zlib.compress(b"\0\0\0\0\0")) + chunk(b"IEND", b"")
    try:
        write(fail, tag_png(blank, keys))
    except OSError:
        pass
    return "", True


def main():
    try:
        os.nice(10)
    except OSError:
        pass
    cache = cache_dir()
    for path in sys.argv[1:]:
        thumb, failed = make(path, cache)
        print(json.dumps({"path": path, "fail": True} if failed else {"path": path, "thumb": thumb}), flush=True)


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, BrokenPipeError):
        os._exit(0)
