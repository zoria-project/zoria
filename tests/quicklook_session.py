"""The quick look (ROADMAP 29) in a private labwc session: a text, a picture, a PDF and its pages, a folder; the same
file asked for again closes it, Space and Escape close it. Shots in .work/shots/quicklook-*.png.

    python3 tests/quicklook_session.py
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402
from test_quicklook import PDF  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    from PIL import Image, ImageDraw
    SHOTS.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="revish-ql-"))
    (tmp / "notes.md").write_text("# The plan\n\n- first\n- second\n\nNothing here is opened in an application.\n")
    im = Image.new("RGB", (640, 400), "#203040")
    ImageDraw.Draw(im).ellipse((220, 100, 420, 300), fill="#f0a030")
    im.save(tmp / "sun.png")
    (tmp / "paper.pdf").write_bytes(PDF)
    with session("STANDARD") as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def st():
            try:
                return json.loads(call("quicklook", "state") or "{}")
            except ValueError:
                return {}

        def wait(cond, seconds=20):
            t0 = time.time()
            while time.time() - t0 < seconds:
                s = st()
                if cond(s):
                    return s
                time.sleep(0.3)
            return st()

        def look(name, kind):
            call("quicklook", "open", str(tmp / name) if name else str(tmp))
            s = wait(lambda s: s.get("kind") == kind and not s.get("loading"))
            time.sleep(1.0)
            subprocess.run(["grim", str(SHOTS / f"quicklook-{kind}.png")], env=env, check=True)
            return s

        s = look("notes.md", "text")
        check(s.get("shown") and s.get("kind") == "text" and s.get("text", "").startswith("# The plan"), "a text: its words, at once")
        s = look("sun.png", "image")
        check(s.get("kind") == "image" and s.get("preview") == str(tmp / "sun.png"), "a picture: itself (asking for another file replaces the first)")
        s = look("paper.pdf", "pdf")
        check(s.get("kind") == "pdf" and (s.get("pages"), s.get("page")) == (2, 1) and Path(s.get("preview", "/x")).is_file(), f"a PDF: its first page of two ({s.get('page')}/{s.get('pages')})")
        call("quicklook", "turn", "1")
        s = wait(lambda s: s.get("page") == 2 and not s.get("loading"))
        check(s.get("page") == 2, "the next page")
        s = look("", "folder")
        check(s.get("kind") == "folder" and "notes.md" in s.get("text", ""), "a folder: what is in it")
        call("quicklook", "open", str(tmp))
        check(wait(lambda s: s.get("shown") is False).get("shown") is False, "the same one asked for again puts it away")
        # wtype's first key in a session only brings its keymap: it is never delivered (the lock's test sees the same)
        call("quicklook", "open", str(tmp / "notes.md"))
        time.sleep(1.0)
        subprocess.run(["wtype", "-k", "Control_L"], env=env, timeout=10)
        time.sleep(0.5)
        check(st().get("shown") is True, "a key that means nothing here leaves it open")
        call("quicklook", "close")
        for name, keys in (("Escape", ["-k", "Escape"]), ("Space", [" "]), ("Space, as a key", ["-k", "space"])):
            call("quicklook", "open", str(tmp / "notes.md"))
            wait(lambda s: s.get("shown") and s.get("kind") == "text")
            time.sleep(0.8)
            r = subprocess.run(["wtype", *keys], env=env, timeout=10, capture_output=True, text=True)
            ok = wait(lambda s: s.get("shown") is False, 6).get("shown") is False
            check(ok, f"{name} closes it" + ("" if ok else f" (wtype: {r.returncode} {r.stderr.strip()[:80]})"))
            call("quicklook", "close")
    print("quick look: all good" if not fails else f"quick look: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
