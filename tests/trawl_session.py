#!/usr/bin/env python3
"""TRAWL as a person uses it (ROADMAP 216), in a private Wayfire session: real keys and a real pointer through the compositor.
Dragging in the tab tree, the keys, the row's buttons, full screen, two pages side by side, the print and open windows, a
private window, quitting and coming back, the list under a sign-in field (from a stand-in keyring on the session's own bus,
never the user's), bookmarks from another browser, and the ways it is called from outside. Pages come from a server of the test's own
and say what reached them; what TRAWL holds is read from the session it writes down. Pictures: .work/shots/trawl-*.png.

    python3 tests/trawl_session.py [first|tree|keys|buttons|full|pair|dialogs|private|again|sign|notes|bring|port|years|small|news|downloads|sound|read|top|two|calls|screens ...]
"""
import contextlib
import http.server
import json
import os
import shutil
import socket
import socketserver
import ssl
import subprocess
import sys
import threading
import time
import urllib.parse
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"
TRAWL = [str(ROOT / "bin/zoria-dragnet")]
ROW = 28                                         # a tab's height at the side, in GHOST at the usual size
KEYS = {" ": "SPACE", ".": "DOT", "/": "SLASH", "-": "MINUS", ",": "COMMA", ";": "SEMICOLON", "=": "EQUAL"}
fails, said, wanted = [], [], []          # wanted: every address the server was asked for


def check(ok, what, shot=None):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)
        if shot:
            shot("fail-%d" % len(fails))
    return bool(ok)


def until(want, seconds=8):
    end = time.time() + seconds
    while time.time() < end:
        got = want()
        if got:
            return got
        time.sleep(0.15)
    return want()


SIGN = """<style>input{position:fixed;left:40px;width:280px;height:30px;border:0;padding:0;background:#fff;font-size:16px}</style>
<form action=/welcome><input id=u style="top:200px"><input id=p type=password style="top:250px"><button style="position:fixed;left:400px;top:250px">in</button></form>
<form><input id=lowu style="bottom:50px"><input id=lowp type=password style="bottom:8px"></form>"""

FEED = "<link rel=alternate type='application/rss+xml' title='Harbour news' href=/feed.xml>"
FILES = {"plan": ("plan.pdf", "filename=plan.pdf"), "name": ("raport ąę #1.txt", "filename*=UTF-8''raport%20%C4%85%C4%99%20%231.txt"), "up": (None, 'filename="../../up.txt"'),
         "program": ("setup.sh", "filename=setup.sh"), "slow": ("slow.zip", "filename=slow.zip"), "cut": ("cut.zip", "filename=cut.zip")}
CUT = []                                             # not empty: a file is cut off in the middle, and asked for again there is no answer
NET = {}                                             # pages with a link into the small nets, once their servers run
TEXT = "<article style='margin-top:200px;font-size:16px'>" + "<p>The hare went over the hill, and the sea was still there when it came back; nobody had moved it, and the moon had not asked.</p>" * 30 + "</article>"

# a keyring that holds two names for one page, unlocked, over the plain way; it owns the real one's name on the session's own bus
KEYRING = """
import sys, dbus, dbus.service, dbus.mainloop.glib
from gi.repository import GLib
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
S, B, O = "org.freedesktop.Secret.", "/org/freedesktop/secrets", dbus.ObjectPath
class Refused(dbus.DBusException): _dbus_error_name = "org.freedesktop.DBus.Error.NotSupported"
class Service(dbus.service.Object):
    @dbus.service.method(S + "Service", in_signature="sv", out_signature="vo")
    def OpenSession(self, way, data):
        if way != "plain": raise Refused("no")
        return dbus.String("", variant_level=1), O(B + "/session/s1")
    @dbus.service.method(S + "Service", in_signature="s", out_signature="o")
    def ReadAlias(self, name): return O(B + "/collection/login")
    @dbus.service.method(S + "Service", in_signature="ao", out_signature="aoo")
    def Unlock(self, what): return what, O("/")
    @dbus.service.method(S + "Service", in_signature="a{ss}", out_signature="aoao")
    def SearchItems(self, want):
        print("asked for", want.get("origin"), flush=True)
        return [O(i.path) for i in items if want.get("origin") == sys.argv[1]], dbus.Array([], signature="o")
class Session(dbus.service.Object):
    @dbus.service.method(S + "Session")
    def Close(self): pass
class Collection(dbus.service.Object):
    @dbus.service.method(S + "Collection", in_signature="a{sv}(oayays)b", out_signature="oo")
    def CreateItem(self, about, secret, over):
        user = about[S + "Item.Attributes"]["username"]
        print("kept", user, bytes(secret[2]).decode(), flush=True)
        items.append(Item(bus, B + "/collection/login/i%d" % len(items), user))
        return O(items[-1].path), O("/")
class Item(dbus.service.Object):
    def __init__(self, bus, path, user): self.path, self.user = path, user; super().__init__(bus, path)
    @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ss", out_signature="v")
    def Get(self, face, name):
        return dbus.Dictionary({"origin": sys.argv[1], "username": self.user, "xdg:schema": "io.github.zoria_project.trawl.password"}, signature="ss", variant_level=1)
    @dbus.service.method(S + "Item", in_signature="o", out_signature="(oayays)")
    def GetSecret(self, session):
        print("gave", self.user, flush=True)
        return session, dbus.ByteArray(b""), dbus.ByteArray(("word-of-" + self.user).encode()), "text/plain"
bus = dbus.SessionBus()
name = dbus.service.BusName("org.freedesktop.secrets", bus, do_not_queue=True)
service, session = Service(bus, B), Session(bus, B + "/session/s1")
collection = Collection(bus, B + "/collection/login")
items = [Item(bus, B + "/collection/login/i%d" % n, u) for n, u in enumerate(("ada", "grace"))]
print("ready", flush=True)
GLib.MainLoop().run()
"""


class Pages(http.server.BaseHTTPRequestHandler):
    """/NAME is a page called NAME that reports keys, presses, its size and its full screen to /said."""
    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        if u.path == "/said":
            q = urllib.parse.parse_qs(u.query)
            said.append((q["page"][0], q["what"][0]))
            self.send_response(204)
            self.end_headers()
            return
        wanted.append(self.path)
        if u.path == "/feed.xml":
            now = time.strftime("%a, %d %b %Y %H:%M:%S GMT", time.gmtime(time.time() - 1800))
            feed = f"""<rss version="2.0"><channel><title>Harbour news</title><link>http://{self.headers['Host']}/site</link>
<item><title>A boat came in</title><link>http://{self.headers['Host']}/boat</link><pubDate>{now}</pubDate></item></channel></rss>""".encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/rss+xml")
            self.send_header("Content-Length", str(len(feed)))
            self.end_headers()
            self.wfile.write(feed)
            return
        if u.path.startswith("/file/"):
            self.file(u.path[6:])
            return
        if u.path == "/cdx/search/cdx":                          # the archive's list of a page's copies
            self.send_response(200)
            self.end_headers()
            self.wfile.write(json.dumps([["timestamp"], ["20010203040506"], ["20090203040506"], ["20190203040506"]]).encode())
            return
        name = urllib.parse.unquote(u.path[1:]) or "root"
        if name.startswith("slow"):
            time.sleep(3)
        body = f"""<!doctype html><title>{name}</title><body style="margin:0;background:#345;color:#fff;font:40px sans-serif;height:100vh">
<div style="padding:30px">{name}</div><a id=link href="/{name}-next" target=_blank style="position:fixed;left:30px;top:120px;color:#fff">next</a>
{SIGN if name.startswith("sign") else TEXT if name.startswith("text") else FEED if name == "site" else NET.get(name, "")}<script>const say=w=>fetch('/said?page={urllib.parse.quote(name)}&what='+encodeURIComponent(w));
addEventListener('keydown',e=>say('key '+e.key));addEventListener('mousedown',e=>say('press '+e.clientX+' '+e.clientY));
addEventListener('resize',()=>say('size '+innerWidth+' '+innerHeight));addEventListener('fullscreenchange',()=>say(document.fullscreenElement?'full':'not full'));
addEventListener('dblclick',()=>document.documentElement.requestFullscreen());
for(const i of document.querySelectorAll('input'))i.oninput=()=>say('typed '+i.id+' '+i.value);say('open '+innerWidth+' '+innerHeight)</script>""".encode()
        self.send_response(200 if name != "favicon.ico" else 404)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def file(self, what):
        """a file to save: whole at once, slowly, or cut off in the middle"""
        size = 2_000_000 if what in ("slow", "cut") else 30_000
        if CUT:
            CUT.append(True)
            if len(CUT) > 2:                                     # and then the server is not there at all
                self.connection.shutdown(socket.SHUT_RDWR)
                return
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Disposition", "attachment; " + FILES[what][1])
        self.send_header("Content-Length", str(size))
        self.end_headers()
        try:
            for at in range(0, size, 50_000):
                if what == "cut" and at >= 400_000 and (CUT or wanted.count(self.path) == 1):
                    self.connection.shutdown(socket.SHUT_RDWR)
                    return
                self.wfile.write(b"x" * min(50_000, size - at))
                if what == "slow":
                    time.sleep(0.15)
        except OSError:
            pass

    def log_message(self, *a):
        pass


class Hand:
    """TRAWL in the session, its keys and pointer, and what it says of itself."""
    def __init__(self, env, port):
        self.work, self.env, self.site = Path(env["ZORIA_WORK"]), env, f"http://127.0.0.1:{port}"
        for d in ("home", "config/dragnet", "data"):
            (self.work / d).mkdir(parents=True, exist_ok=True)
        self.settings = self.work / "config/dragnet/settings.json"
        # tests ask nobody outside: no filter lists, searches come here, and no other name is even looked up (below)
        self.prefs()
        # and no sound: the engine is told so, and neither a sound server nor a card is to be found
        self.app = {**env, "PULSE_SERVER": "unix:/nonexistent", "PIPEWIRE_REMOTE": "/nonexistent", "ALSA_CONFIG_PATH": "/dev/null", "HOME": str(self.work / "home"), "TMPDIR": str(self.work), "XDG_DATA_HOME": str(self.work / "data"),
                    "QT_QPA_PLATFORM": "wayland", "QTWEBENGINE_CHROMIUM_FLAGS": "--disable-gpu --mute-audio --host-resolver-rules=\"MAP old.example 127.0.0.1 , MAP * ~NOTFOUND , EXCLUDE 127.0.0.1\""}
        self.file = self.work / "config/dragnet/state.json"
        self.proc, self.at, self.outputs = None, (640, 400), {}

    # ---- the program
    def prefs(self, **more):
        self.settings.write_text(json.dumps({"lists": [], "search": self.site + "/found?q=%s", "archive": self.site, **more}))

    def tab(self, name, **more):
        return {"u": f"{self.site}/{name}", "t": name, **more}

    def seed(self, tree, pinned=()):
        self.file.write_text(json.dumps({"windows": [{"w": 1180, "h": 670, "pinned": list(pinned), "tree": tree}]}))

    def start(self, *args, windows=1):
        self.proc = subprocess.Popen([*TRAWL, *args], env=self.app, stdout=open(self.work / "trawl.log", "a"), stderr=subprocess.STDOUT)
        ok = until(lambda: len(self.views()) >= windows, 20)
        time.sleep(1.5)
        return ok

    def call(self, *args):
        return subprocess.run([*TRAWL, *args], env=self.app, capture_output=True, text=True, timeout=15).returncode

    def alive(self):
        return self.proc is not None and self.proc.poll() is None

    def stop(self):
        if self.alive():
            self.call("--show")
            self.key("ctrl", "q")
            try:
                self.proc.wait(8)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait(5)
                return False
        return True

    # ---- what there is
    def views(self, every=False):
        got = [v for v in wl.wayfire_call(self.env, "window-rules/list-views") or [] if v.get("role") == "toplevel" and v.get("mapped") and self.proc and v.get("pid") == self.proc.pid]
        return sorted((v for v in got if every or v.get("parent", -1) == -1), key=lambda v: v["id"])

    def view(self, private=False):
        return next((v for v in self.views() if v["title"].endswith("(private)") == private), None)

    def title(self):
        v = next((v for v in self.views(True) if v.get("activated")), None)
        return v["title"] if v else ""

    def front(self, name, private=False):
        return until(lambda: self.title() == name + (" — TRAWL (private)" if private else " — TRAWL"))

    def held(self, window=0):
        """The tabs in words, as they were last written down: "P* A(B) work[C D]"."""
        try:
            w = json.loads(self.file.read_text())["windows"][window]
        except (OSError, ValueError, LookupError):
            return ""
        name = lambda x: urllib.parse.urlparse(x["u"]).path[1:] if x["u"].startswith("http") else "new"  # noqa: E731

        def words(tree):
            out = []
            for x in tree:
                below = words(x.get("c", []))
                out.append(f"{x['g']}[{below}]" if "g" in x else name(x) + (f"({below})" if below else ""))
            return " ".join(out)
        return " ".join([name(x) + "*" for x in w.get("pinned", [])] + [words(w["tree"])]).strip()

    def holds(self, want, seconds=8):
        return until(lambda: self.held() == want, seconds)

    def shot(self, tag):
        f = SHOTS / f"trawl-{tag}.png"
        subprocess.run(["grim", str(f)], env=self.env)
        return Image.open(f).convert("RGB")

    # ---- the hand
    def press(self, name, down):
        wl.wayfire_call(self.env, "stipc/feed_key", {"key": "KEY_" + name, "state": down})

    def key(self, *names):
        code = {"ctrl": "LEFTCTRL", "shift": "LEFTSHIFT", "alt": "LEFTALT"}
        names = [code.get(n, KEYS.get(n, n.upper())) for n in names]
        for n in names:
            self.press(n, True)
        for n in reversed(names):
            self.press(n, False)
        time.sleep(0.35)

    def type(self, text):
        for c in text:
            shifted = c.isupper() or c in ":>"
            k = {":": "SEMICOLON", ">": "DOT"}.get(c) or KEYS.get(c, c.upper())
            if shifted:
                self.press("LEFTSHIFT", True)
            self.press(k, True)
            self.press(k, False)
            if shifted:
                self.press("LEFTSHIFT", False)
        time.sleep(0.4)

    def move(self, x, y):
        wl.wayfire_call(self.env, "stipc/move_cursor", {"x": x, "y": y})
        self.at = (x, y)

    def button(self, mode, which="BTN_LEFT"):
        wl.wayfire_call(self.env, "stipc/feed_button", {"combo": which, "mode": mode})

    def click(self, x, y, times=1, which="BTN_LEFT"):
        self.move(x, y)
        time.sleep(0.15)
        for _ in range(times):
            self.button("press", which)
            self.button("release", which)
        time.sleep(0.5)

    def drag(self, a, b, tag=None):
        self.move(*a)
        time.sleep(0.2)
        self.button("press")
        time.sleep(0.15)
        for i in range(1, 13):
            self.move(a[0] + (b[0] - a[0]) * i / 12, a[1] + (b[1] - a[1]) * i / 12)
            time.sleep(0.04)
        self.move(b[0] + 1, b[1])
        time.sleep(0.3)
        if tag:
            self.shot(tag)
        self.button("release")
        time.sleep(0.7)

    # ---- places in the window (its corner moves; the row at the top is 37 high, the side 249 wide)
    def place(self, x, y, private=False):
        v = self.view(private)
        g, o = v["geometry"], self.screens()[v["output-id"]]["geometry"]
        return o["x"] + g["x"] + (x if x >= 0 else g["width"] + x), o["y"] + g["y"] + (y if y >= 0 else g["height"] + y)

    def screens(self):
        if not self.outputs:
            self.outputs = {o["id"]: o for o in wl.wayfire_call(self.env, "window-rules/list-outputs")}
        return self.outputs

    def rows(self):
        """Every row at the side by name, with the middle of it: the lit one is found on the screen, the rest counted from it."""
        w = json.loads(self.file.read_text())["windows"][0]
        names, lit = [], None

        def walk(tree):
            nonlocal lit
            for x in tree:
                if x.get("now"):
                    lit = len(names)
                names.append(x["g"] if "g" in x else urllib.parse.urlparse(x["u"]).path[1:])
                if x.get("open", True):
                    walk(x.get("c", []))
        walk(w["tree"])
        x, top = self.place(200, 40)
        self.move(x + 500, top + 300)
        time.sleep(0.2)
        im = self.shot("rows")
        y = next((y for y in range(int(top), im.height) if min(im.getpixel((int(x) + 30, y))) > 200), None)
        if lit is None or y is None:
            raise RuntimeError(f"no lit tab at the side ({self.held()})")
        return {n: (x - 80, y + ROW // 2 + (i - lit) * ROW) for i, n in enumerate(names)}


# ---------------------------------------------------------------- what is tried
def first(h):
    """the very first start: no tabs, no history, no bookmarks"""
    h.start()
    check(h.view(), f"it starts with nothing kept: {h.title()}", h.shot)

    def field_height(tag):                           # from the box's upper line to the one under the field
        im, x = h.shot(tag).convert("L"), int(h.place(590, 0)[0]) - 370
        top = int(h.place(0, 60)[1])
        lines = [y for y in range(top, top + 140) if im.getpixel((x, y)) > 30 and im.getpixel((x, y - 1)) <= 30]
        return lines[1] - lines[0] if len(lines) > 1 else 0
    h.key("ctrl", "l")
    empty = field_height("field-empty")
    h.type("a")
    typed = field_height("field-typed")
    check(empty >= typed - 2 > 0, f"the field under Ctrl+L is no lower with nothing to offer than with something: {empty}, {typed}")
    h.key("esc")


def tree(h):
    h.seed([h.tab("A", now=True), h.tab("B"), h.tab("C"), {"g": "work", "open": True, "c": [h.tab("D"), h.tab("E")]}], [h.tab("P")])
    h.start()
    check(h.front("A") and h.holds("P* A B C work[D E]"), f"the tree of last time is there: {h.held()}", h.shot)

    def drag(name, to, where, want, what):
        r = h.rows()
        dy = {"on": 0, "above": -ROW // 2 + 2, "below": ROW // 2 - 2}[where]
        x, y = r[to]
        h.drag(r[name], (x, y + dy), "drag-" + name.lower())
        check(h.holds(want), f"{what}: {h.held()}", h.shot)

    drag("B", "A", "on", "P* A(B) C work[D E]", "B dropped onto A lies under it")
    drag("C", "work", "on", "P* A(B) work[D E C]", "C dropped onto the group's name is in the group")
    drag("E", "D", "above", "P* A(B) work[E D C]", "E above D: the order changes inside the group")
    drag("D", "A", "above", "P* D A(B) work[E C]", "D above A: out of the group, to the top")
    drag("B", "E", "on", "P* D A work[E(B) C]", "B onto E: from under A to under a tab in the group")
    drag("work", "D", "above", "P* work[E(B) C] D A", "the group dragged to the top, with what is in it")
    drag("work", "A", "on", "P* work[E(B) C] D A", "a group is not dropped into a tab")
    r = h.rows()
    h.drag(r["A"], (r["A"][0], h.place(0, -120)[1]))
    check(h.holds("P* work[E(B) C] D A"), f"dropped on the empty place below: last, and still one of it: {h.held()}", h.shot)
    pin = h.place(38, 62)
    h.drag(r["D"], pin, "drag-pin")
    check(h.holds("P* work[E(B) C] D A") or h.held().startswith("P* D*"), f"dropped on the pinned row, no tab is lost: {h.held()}", h.shot)
    h.click(*h.rows()["work"])
    check(until(lambda: '"open":false' in h.file.read_text().replace(" ", "")), "a press on the group's name folds it", h.shot)
    time.sleep(3)                                   # what is written down follows by two seconds and a half
    h.click(*h.rows()["D"])
    check(h.front("D"), f"a press on a tab shows it: {h.title()}", h.shot)
    h.click(*h.rows()["work"])
    h.click(*pin)
    check(h.front("P"), f"a press on the pinned one shows it: {h.title()}", h.shot)
    h.key("ctrl", "2")
    time.sleep(3)
    x, y = h.rows()["C"]                            # the middle button closes one too, but ZORIA keeps it for its window ring
    h.click(h.place(235, 0)[0], y)
    check(h.holds("P* work[E(B)] D A"), f"the × at the end of a row closes that tab: {h.held()}", h.shot)
    check(h.alive(), "TRAWL is alive after all of it")


def keys(h):
    h.seed([h.tab("A", now=True), h.tab("B"), h.tab("C")])
    h.start()
    h.front("A")
    until(lambda: ("A", "open") in [(p, w.split()[0]) for p, w in said])
    said.clear()
    h.click(*h.place(700, 400))
    h.type("q")
    h.key("esc")
    check(until(lambda: ("A", "key q") in said and ("A", "key Escape") in said), f"letters and Escape reach the page when nothing of TRAWL's is open: {said}", h.shot)
    said.clear()
    h.key("ctrl", "l")
    h.shot("field")
    h.type(h.site[7:] + "/typed")
    h.key("enter")
    check(h.front("typed"), f"Ctrl+L, an address, Enter: {h.title()}", h.shot)
    check(not [w for p, w in said if w.startswith("key") and w != "key Control"], f"what is typed into the field does not reach the page: {said}")
    said.clear()
    h.key("ctrl", "l")
    h.key("esc")
    time.sleep(0.5)
    check(not [w for _, w in said if "Escape" in w], "Escape closes the field, and is the field's")
    h.key("esc")
    check(until(lambda: ("typed", "key Escape") in said), f"the next Escape is the page's: {said}", h.shot)
    h.key("ctrl", "t")
    h.type(h.site[7:] + "/new")
    h.key("enter")
    check(h.front("new") and h.holds("typed B C new"), f"Ctrl+T and an address: {h.held()}", h.shot)
    h.key("ctrl", "tab")
    check(h.front("typed"), f"Ctrl+Tab goes round: {h.title()}", h.shot)
    h.key("ctrl", "shift", "tab")
    check(h.front("new"), f"Ctrl+Shift+Tab goes back: {h.title()}", h.shot)
    h.key("ctrl", "w")
    check(h.holds("typed B C"), f"Ctrl+W closes it: {h.held()}", h.shot)
    h.key("ctrl", "shift", "t")
    check(h.front("new") and h.holds("typed B C new"), f"Ctrl+Shift+T brings it back: {h.held()}", h.shot)
    h.key("ctrl", "2")
    check(h.front("B"), "Ctrl+2 is the second tab", h.shot)
    h.key("ctrl", "l")
    h.type("> history")
    h.key("enter")
    h.shot("history")
    h.key("ctrl", "h")
    said.clear()
    h.type("w")
    check(until(lambda: ("B", "key w") in said), "after a command and a closed drawer the keys are the page's again", h.shot)
    h.key("ctrl", "f")
    h.type("b")
    h.shot("find")
    h.key("esc")
    said.clear()
    h.key("esc")
    check(until(lambda: ("B", "key Escape") in said), "find closed with Escape; the next one is the page's", h.shot)


def buttons(h):
    h.seed([h.tab("A", now=True), h.tab("B")])
    h.start()
    h.front("A")
    g = h.view()["geometry"]
    x, y = h.place(40, 18)
    h.drag((x, y), (x + 30, y + 60))
    n = h.view()["geometry"]
    check(abs(n["x"] - g["x"] - 30) < 12 and abs(n["y"] - g["y"] - 60) < 12, f"the window is moved by its row: {g['x']},{g['y']} to {n['x']},{n['y']}", h.shot)
    h.drag((n["x"] + n["width"] - 2, n["y"] + 200), (n["x"] + n["width"] - 200, n["y"] + 200))
    s = h.view()["geometry"]
    check(abs(n["width"] - s["width"] - 198) < 14, f"and made narrower by its edge: {n['width']} to {s['width']}", h.shot)
    h.click(*h.place(40, 18), times=2)
    m = until(lambda: h.view() if h.view()["tiled-edges"] == 15 else None)
    check(m, f"a double click on the row maximises: {h.view()['geometry']}", h.shot)
    h.click(*h.place(40, 18), times=2)
    check(until(lambda: h.view()["tiled-edges"] == 0) and abs(h.view()["geometry"]["width"] - s["width"]) < 4, f"and another brings the size back: {h.view()['geometry']}", h.shot)
    h.click(*h.place(-52, 18))
    check(until(lambda: not h.views()) is not None and not h.views() and h.alive(), "the — button hides the window; TRAWL runs on", h.shot)
    h.call("--show")
    check(until(h.views) and h.front("A") and h.holds("A B"), f"called again it is back, its tabs with it: {h.held()}", h.shot)
    time.sleep(1.5)                                 # a press in the first moment after it is back is lost
    h.click(*h.place(-20, 18))
    try:
        code = h.proc.wait(8)
    except subprocess.TimeoutExpired:
        code = "still running"
    check(code == 0, f"the × button closes the last window, and TRAWL ends: {code}", h.shot)


def full(h):
    h.seed([h.tab("A", now=True)])
    h.start()
    h.front("A")
    until(lambda: said)
    said.clear()
    before, row = h.view()["geometry"], h.shot("before-full").crop((60, 52, 400, 86))
    h.key("f11")
    check(until(lambda: h.view()["fullscreen"]), "F11: full screen")
    check(until(lambda: ("A", "size 1280 720") in said), f"the page has the whole screen, nothing of TRAWL's over it: {said}", h.shot)
    h.shot("full")
    h.key("f11")
    check(until(lambda: not h.view()["fullscreen"]) and abs(h.view()["geometry"]["width"] - before["width"]) < 4, f"F11 again: as it was {h.view()['geometry']}", h.shot)
    h.key("f11")
    h.key("esc")
    check(until(lambda: not h.view()["fullscreen"]), "Escape leaves it too", h.shot)
    said.clear()
    h.click(*h.place(700, 400), times=2)
    check(until(lambda: h.view()["fullscreen"] and ("A", "full") in said), f"a page asks for the full screen and has it: {said}", h.shot)
    h.key("esc")
    check(until(lambda: not h.view()["fullscreen"] and ("A", "not full") in said), f"Escape: the page and the window both leave it: {said}", h.shot)
    check(abs(h.view()["geometry"]["width"] - before["width"]) < 4, f"and the window has its size: {h.view()['geometry']}", h.shot)
    h.move(700, 400)
    time.sleep(0.4)
    check(max(ImageStat.Stat(ImageChops.difference(row, h.shot("after-full").crop((60, 52, 400, 86)))).mean) < 1, "its row is back", h.shot)


def pair(h):
    h.seed([h.tab("A", now=True), h.tab("B"), h.tab("C")])
    h.start()
    h.front("A")
    h.key("ctrl", "2")
    h.front("B")
    said.clear()
    h.key("ctrl", "shift", "e")
    time.sleep(1.5)
    im = h.shot("pair")
    x0, y0 = h.place(252, 300)
    x1 = h.place(-3, 0)[0]
    blue = [x for x in range(int(x0), int(x1)) if im.getpixel((x, int(y0))) == (0x33, 0x44, 0x55)]
    gap = [x for x in range(blue[0], blue[-1]) if x not in set(blue)] if blue else []
    check(blue and gap and len(gap) < 12, f"two pages, with a line between them ({len(blue)} px of pages, the line at {gap[:1]})", h.shot)
    check(h.title().startswith("B"), f"the one that was in front stays so: {h.title()}")
    if not gap:
        return
    mid = gap[0] + 1
    said.clear()
    h.click(mid + 100, y0)
    check(h.front("A") and until(lambda: any(p == "A" and w.startswith("press") for p, w in said)), f"a press in the other page: it is in front, and the press is the page's: {h.title()} {said}", h.shot)
    said.clear()
    h.type("k")
    check(until(lambda: ("A", "key k") in said), f"and the keys go there: {said}", h.shot)
    said.clear()
    h.drag((mid, y0), (mid + 150, y0), "pair-drag")
    sizes = until(lambda: [w for p, w in said if p == "B" and w.startswith("size")] and [w for p, w in said if p == "A" and w.startswith("size")])
    im = h.shot("pair-wide")
    now = [x for x in range(int(x0), int(x1)) if im.getpixel((x, int(y0))) != (0x33, 0x44, 0x55)]
    check(sizes and now and abs(now[0] - gap[0] - 150) < 12, f"the line between them is dragged: {gap[0]} to {now[:1]}", h.shot)
    h.key("ctrl", "3")
    check(h.front("C"), "a third tab is shown alone", h.shot)
    im = h.shot("pair-third")
    check(all(im.getpixel((x, int(y0))) == (0x33, 0x44, 0x55) for x in range(int(x0) + 4, int(x1) - 4)), "over the whole width", h.shot)
    h.key("ctrl", "1")
    time.sleep(1)
    im = h.shot("pair-back")
    check(any(im.getpixel((x, int(y0))) != (0x33, 0x44, 0x55) for x in range(int(x0) + 4, int(x1) - 4)), "back to one of the two: both are there again", h.shot)
    h.key("ctrl", "shift", "e")
    time.sleep(1)
    im = h.shot("pair-off")
    check(all(im.getpixel((x, int(y0))) == (0x33, 0x44, 0x55) for x in range(int(x0) + 4, int(x1) - 4)), "Ctrl+Shift+E again: one page", h.shot)


def dialogs(h):
    h.seed([h.tab("A", now=True)])
    h.start()
    h.front("A")
    for keys_, name in ((("ctrl", "p"), "print"), (("ctrl", "o"), "open")):
        h.key(*keys_)
        d = until(lambda: next((v for v in h.views(True) if v["id"] != h.view()["id"]), None) or next((v for v in wl.wayfire_call(h.env, "window-rules/list-views") or [] if v.get("role") == "toplevel" and v.get("mapped") and v.get("activated") and v["pid"] != h.proc.pid), None), 10)
        time.sleep(1)
        h.shot(name)
        check(d, f"the {name} window opens", h.shot)
        if d:
            again = next((v for v in wl.wayfire_call(h.env, "window-rules/list-views") or [] if v["id"] == d["id"]), {})
            check(again.get("activated"), f"it is in front: {again.get('title')} ({again.get('app-id')}), {again.get('geometry')}", h.shot)
        h.key("esc")
        check(until(lambda: not d or d["id"] not in [v["id"] for v in wl.wayfire_call(h.env, "window-rules/list-views") or []]), f"Escape closes the {name} window", h.shot)
        check(h.alive() and h.front("A"), f"TRAWL is there after the {name} window", h.shot)
        said.clear()
        h.type("d")
        check(until(lambda: ("A", "key d") in said), f"and the keys are the page's: {said}", h.shot)


def private(h):
    h.seed([h.tab("A", now=True)])
    h.start()
    h.front("A")
    h.key("ctrl", "shift", "n")
    check(until(lambda: h.view(True)), "Ctrl+Shift+N: a private window beside the usual one", h.shot)
    if not h.view(True):
        return
    h.key("ctrl", "l")
    h.type(h.site[7:] + "/secret")
    h.key("enter")
    check(h.front("secret", True), f"a page in it: {h.title()}", h.shot)
    h.shot("private")
    h.key("ctrl", "shift", "w")
    check(until(lambda: not h.view(True)) and h.alive() and h.view(), "closed, the usual one stays", h.shot)
    time.sleep(3)
    kept = [str(f.relative_to(h.work)) for d in ("config/dragnet", "data/dragnet") for f in (h.work / d).rglob("*") if f.is_file() and b"secret" in f.read_bytes()]
    check(not kept, f"nothing of it is written down: {kept}")


def again(h):
    h.seed([h.tab("A", now=True), h.tab("B")])
    h.start()
    h.front("A")
    h.key("ctrl", "2")
    h.key("ctrl", "l")
    h.type(h.site[7:] + "/later")
    h.key("enter")
    h.front("later")
    h.key("ctrl", "q")
    try:
        code = h.proc.wait(8)
    except subprocess.TimeoutExpired:
        code = "still running"
    check(code == 0 and h.held() == "A later", f"Ctrl+Q ends it at once, the tabs written down: {code}, {h.held()}", h.shot)
    h.start()
    check(h.front("later") and h.holds("A later"), f"started again: the same tabs, the same one in front: {h.title()}", h.shot)
    h.key("alt", "left")
    check(h.front("B"), f"with what was before it: Alt+Left is {h.title()}", h.shot)


def port(h):
    """the start page: its field, CAST, a bookmark's button; the trawler in the row; the line at the foot"""
    (h.work / "config/dragnet/bookmarks.txt").unlink(missing_ok=True)      # one bookmark, one button: at a known place
    h.seed([h.tab("A", now=True), h.tab("slow-one")])
    h.start()
    h.front("A")
    until(lambda: said)
    h.key("ctrl", "d")
    boat = lambda: h.shot("boat").crop([int(v) for v in (*h.place(-128, 6), *h.place(-72, 32))])  # noqa: E731
    foot = lambda: h.shot("foot").crop([int(v) for v in (*h.place(4, -23), *h.place(600, -3))])  # noqa: E731
    differ = lambda a, b: sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) > 0.3  # noqa: E731
    h.move(*h.place(700, 400))
    time.sleep(0.5)
    still, line = boat(), foot()
    time.sleep(0.4)
    check(not differ(still, boat()), "the trawler lies still when nothing loads")
    h.move(*h.place(300, 190))                                    # the link "next"
    time.sleep(0.7)
    check(differ(line, foot()), "a link under the pointer: the line at the foot shows its address", h.shot)
    h.shot("foot-link")
    h.move(*h.place(700, 400))
    time.sleep(0.7)
    check(not differ(line, foot()), "off the link: the line is as it was", h.shot)
    h.key("ctrl", "2")
    time.sleep(1)
    one = boat()
    time.sleep(0.4)
    check(differ(one, boat()), "while a page loads the trawler hauls", h.shot)
    def rests():
        one = boat()
        time.sleep(0.4)
        return not differ(one, boat())
    check(until(rests, 10), "and lies still when the page is there", h.shot)
    h.click(*h.place(-101, 18))
    check(h.front("TRAWL"), f"a press on the trawler: the start page: {h.title()}", h.shot)
    time.sleep(1.5)
    h.move(*h.place(270, 600))
    h.shot("port")
    x0, y0 = h.place(250, 38)
    mid = x0 + 465
    h.type("hare")
    h.key("enter")
    check(h.front("found") and any("found?q=hare" in w for w in wanted), f"words and Enter in its field: a search: {h.title()}", h.shot)
    h.click(*h.place(-101, 18))
    h.front("TRAWL")
    time.sleep(1.2)
    h.click(mid - 100, y0 + 272)
    h.type(h.site[7:] + "/cast")
    h.click(mid + 280, y0 + 272)
    check(h.front("cast"), f"an address and CAST: {h.title()}", h.shot)
    h.click(*h.place(-101, 18))
    h.front("TRAWL")
    time.sleep(1.2)
    h.click(mid, y0 + 397)
    check(h.front("A"), f"a press on the bookmark's button: {h.title()}", h.shot)
    h.stop()
    h.prefs(status=False)
    said.clear()
    h.seed([h.tab("A", now=True)])
    h.start()
    h.front("A")
    size = until(lambda: next((w for p, w in said if w.split()[0] in ("open", "size") and int(w.split()[2]) >= 630), None))
    check(size, f"with the line turned off the page has its room: {[w for _, w in said]}", h.shot)


def years(h):
    """the dial of years, from an archive of the test's own"""
    old = h.site.replace("127.0.0.1", "old.example")
    h.seed([h.tab("A", now=True), {"u": old + "/then", "t": "then"}])
    h.start()
    h.front("A")
    wanted.clear()
    before = h.shot("years-before")
    h.key("ctrl", "alt", "y")
    time.sleep(0.7)
    im = h.shot("years-no")
    check(not any("cdx" in w for w in wanted) and sum(ImageStat.Stat(ImageChops.difference(before.crop((300, 600, 900, 720)), im.crop((300, 600, 900, 720)))).mean) > 0.3, "a page of this machine: a sentence, and nobody is asked", h.shot)
    h.key("ctrl", "2")
    if not check(h.front("then"), f"a page of another name: {h.title()}", h.shot):
        return
    h.key("ctrl", "alt", "y")
    check(until(lambda: any("cdx" in w for w in wanted)), "opened there it asks the archive")
    time.sleep(1)
    h.shot("years")
    copy = lambda y: until(lambda: h.title().startswith(f"web/{y}"))  # noqa: E731
    h.key("left")
    check(copy(2019), f"the left arrow: the newest copy: {h.title()[:60]}", h.shot)
    h.key("left")
    check(copy(2009), f"again: the one before it: {h.title()[:60]}", h.shot)
    h.shot("years-copy")
    im = lambda: h.shot("years-chip").crop([int(v) for v in (*h.place(300, -100), *h.place(700, -60))])  # noqa: E731
    shown = im()
    chip = h.place(-292, 18)
    h.click(*chip)
    gone = im()
    check(sum(ImageStat.Stat(ImageChops.difference(shown, gone)).mean) > 3 and h.title().startswith("web/2009"), "a press on the year beside the address closes the dial, the copy stays", h.shot)
    h.click(*chip)
    check(sum(ImageStat.Stat(ImageChops.difference(gone, im())).mean) > 3, "and another opens it", h.shot)
    h.key("right")
    check(copy(2019), f"the right arrow goes back: {h.title()[:60]}", h.shot)
    h.key("esc")
    check(h.front("then"), f"Escape: today's page: {h.title()[:60]}", h.shot)


def notes(h):
    """after a sign-in typed by hand: save it, not now, never here"""
    log = open(h.work / "keyring.log", "w")
    ring = subprocess.Popen([sys.executable, "-c", KEYRING, h.site], env=h.env, stdout=log, stderr=subprocess.STDOUT)
    told = (h.work / "keyring.log").read_text
    try:
        until(lambda: "ready" in told())
        h.seed([h.tab("sign-A", now=True)])
        h.start()
        blue = (0x33, 0x44, 0x55)

        def signs(user, word):
            h.key("ctrl", "l")
            h.type(h.site[7:] + "/sign-A")
            h.key("enter")
            h.front("sign-A")
            time.sleep(0.8)
            x0, y0 = h.place(250, 38)
            h.click(x0 + 100, y0 + 215)
            time.sleep(0.6)
            h.type(user)
            h.key("tab")
            h.type(word)
            h.key("enter")
            h.front("welcome")
            until(lambda: h.shot("ask").getpixel((int(x0) + 300, int(y0) + 4)) != blue, 4)
            h.shot("ask-" + user)
            return h.shot("ask").getpixel((int(x0) + 300, int(y0) + 4)) != blue

        def answers():                                      # the three buttons, from the lit one on
            im = h.shot("ask")
            x0, y0 = [int(v) for v in h.place(250, 38)]
            for y in range(y0 + 6, y0 + 40):
                lit = [x for x in range(x0 + 200, im.width - 60) if min(im.getpixel((x, y))) > 200]
                end = next((i for i, x in enumerate(lit) if x != lit[0] + i), len(lit))      # the lit button, not the frames of the others
                if end > 30:
                    return lit[0], lit[end - 1], y + 4
            return None
        check(signs("eve", "tide"), "a sign-in typed by hand: one question over the page", h.shot)
        b = answers()
        if not check(b, "with a first answer that is lit", h.shot):
            return
        check("kept" not in told(), "nothing is kept before the answer")
        h.click((b[0] + b[1]) / 2, b[2])
        check(until(lambda: "kept eve tide" in told()), f"Save: it is in the keyring: {told().split(chr(10))[-3:]}", h.shot)
        check(signs("bob", "reef"), "another name: asked again", h.shot)
        b = answers()
        h.click(b[1] + 40, b[2])
        time.sleep(1)
        check("kept bob" not in told() and h.shot("ask").getpixel([int(v) for v in h.place(550, 42)]) == blue, "Not now: the question goes", h.shot)
        check(signs("bob", "reef"), "Not now: nothing kept, and asked the next time", h.shot)
        h.click(h.place(-50, 0)[0], answers()[2])
        time.sleep(1)
        check("kept bob" not in told() and not signs("kim", "surf"), "Never here: nothing kept, and not asked again on this site", h.shot)
        check("surf" not in told() and not [f for d in ("config/dragnet", "data/dragnet") for f in (h.work / d).rglob("*.json") if "surf" in f.read_text(errors="replace") and "history" not in f.name and "state" not in f.name], "and the word is nowhere in its settings")
    finally:
        ring.terminate()
        ring.wait(5)
        log.close()


def small(h):
    """gemini and gopher, from two servers of the test's own"""
    asked, there = [], {}
    for n in ("one", "two"):
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=127.0.0.1", "-keyout", str(h.work / f"{n}.key"), "-out", str(h.work / f"{n}.crt")], check=True, capture_output=True)

    class Gemini(socketserver.StreamRequestHandler):
        def handle(self):
            c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            c.load_cert_chain(h.work / f"{there['key']}.crt", h.work / f"{there['key']}.key")
            try:
                with c.wrap_socket(self.request, server_side=True) as s:
                    line = s.recv(1100).decode().strip()
                    if not line:
                        return
                    asked.append(line)
                    s.sendall(("20 text/gemini\r\n" + ("# Inner\nThe inner harbour.\n" if line.endswith("inner") else "# Harbour\n=> /inner The inner page\nWords <b>as they are</b>.\n")).encode())
                    s.settimeout(0.2)                       # says it is done, and closes without waiting for the same
                    s.unwrap()
            except OSError:
                pass

    class Gopher(socketserver.StreamRequestHandler):
        def handle(self):
            line = self.rfile.readline().decode().strip()
            asked.append("gopher " + line)
            self.wfile.write(b"Plain words of the hole.\r\n.\r\n" if line == "/t" else f"iA hole\t\tx\t0\r\n0The text\t/t\t127.0.0.1\t{there['gopher']}\r\n.\r\n".encode())

    there["key"] = "one"
    servers = [socketserver.ThreadingTCPServer(("127.0.0.1", 0), k) for k in (Gemini, Gopher)]
    there["gemini"], there["gopher"] = [s.server_address[1] for s in servers]
    for s in servers:
        threading.Thread(target=s.serve_forever, daemon=True).start()
    try:
        NET["net"] = f"<a href='gemini://127.0.0.1:{there['gemini']}/' style='position:fixed;left:30px;top:300px;color:#fff'>out of the web</a>"
        h.seed([h.tab("net", now=True)])
        h.start()
        h.front("net")
        x0, y0 = h.place(250, 38)
        h.click(x0 + 80, y0 + 325)
        check(until(lambda: asked == [f"gemini://127.0.0.1:{there['gemini']}/"]) and until(lambda: h.title().startswith("Harbour")), f"a link in a page leads to gemini: {asked}, {h.title()}", h.shot)
        h.shot("gemini")
        h.key("tab")
        h.key("enter")
        check(until(lambda: h.title().startswith("Inner")), f"a link of that page: {h.title()}", h.shot)
        h.key("alt", "left")
        check(until(lambda: h.title().startswith("Harbour")), f"and back: {h.title()}", h.shot)
        there["key"] = "two"
        asked.clear()
        h.key("ctrl", "l")
        h.type(f"gemini://127.0.0.1:{there['gemini']}/inner")
        h.key("enter")
        time.sleep(2)
        h.shot("gemini-key")
        check(not asked and not h.title().startswith("Inner"), f"the server shows another key: it is asked nothing, and said so: {h.title()}", h.shot)
        h.key("tab")
        h.key("enter")
        check(until(lambda: h.title().startswith("Inner")) and asked, f"trusted by hand, it is asked: {h.title()} {asked}", h.shot)
        h.key("ctrl", "l")
        h.type(f"gopher://127.0.0.1:{there['gopher']}")
        h.key("enter")
        check(until(lambda: "gopher " in asked or "gopher" in asked), f"gopher typed in the field: {asked}", h.shot)
        time.sleep(1)
        h.shot("gopher")
        h.key("tab")
        h.key("enter")
        check(until(lambda: "gopher /t" in asked), f"a line of its menu: {asked}", h.shot)
        time.sleep(1)
        h.shot("gopher-text")
    finally:
        for s in servers:
            s.shutdown()
            s.server_close()


def news(h):
    """a site followed: by the command, on the start page, in the drawer, in the site panel"""
    (h.work / "config/dragnet/bookmarks.txt").unlink(missing_ok=True)
    file = h.work / "config/dragnet/feeds.txt"
    follows = lambda: file.exists() and "/feed.xml" in file.read_text()  # noqa: E731
    h.seed([h.tab("site", now=True)])
    h.start()
    h.front("site")
    time.sleep(1)
    check("/feed.xml" not in wanted, "a feed that is not followed is not asked for")
    h.key("ctrl", "l")
    h.type("> follow this")
    h.key("enter")
    check(until(follows) and until(lambda: "/feed.xml" in wanted), "follow this site: it is kept, and the feed is asked", h.shot)
    time.sleep(1)
    h.click(*h.place(-101, 18))
    h.front("TRAWL")
    time.sleep(1.5)
    h.shot("news")
    h.key("tab")
    h.key("tab")
    h.key("enter")
    check(h.front("boat"), f"its row on the start page leads there: {h.title()}", h.shot)
    h.key("ctrl", "l")
    h.type("> feeds")
    h.key("enter")
    time.sleep(1)
    h.shot("feeds")
    h.click(*h.place(-300, 84))
    check(h.front("site"), f"the drawer's row leads to the site: {h.title()}", h.shot)
    h.click(*h.place(-20, 84))
    check(until(lambda: not follows()), "and its × lets go of it", h.shot)
    h.click(*h.place(-27, 48))
    time.sleep(0.5)
    h.click(*h.place(-208, 18))
    time.sleep(1)
    h.shot("panel")
    x, y = h.place(-150, 38 + 8 + 7 + 31 * 5 + 15)
    h.click(x, y)
    check(until(follows), "the switch in the site panel follows it again", h.shot)


def downloads(h):
    """a file saved: whole, by its name, paused, given up, cut off, a program; what the drawer and SIPHON say of it"""
    NET["files"] = "".join(f"<a href='/file/{k}' style='position:fixed;left:30px;top:{190 + 45 * i}px;color:#fff;font-size:24px'>{k}</a>" for i, k in enumerate(FILES))
    folder, calls = h.work / "home/Downloads", Path(h.env["XDG_RUNTIME_DIR"]) / "xdg-open.calls"
    calls.unlink(missing_ok=True)
    there = lambda: sorted(f.name for f in folder.glob("*")) if folder.exists() else []  # noqa: E731
    kept = lambda: json.loads((h.work / "data/dragnet/downloads.json").read_text())["done"] if (h.work / "data/dragnet/downloads.json").exists() else []  # noqa: E731
    opened = lambda: calls.read_text().splitlines() if calls.exists() else []  # noqa: E731

    def link(what):
        x, y = h.place(250, 38)
        h.click(x + 45, y + 205 + 45 * list(FILES).index(what))
    h.seed([h.tab("files", now=True)])
    h.start()
    h.front("files")
    time.sleep(1)
    link("plan")
    check(until(lambda: there() == ["plan.pdf"] and (folder / "plan.pdf").stat().st_size == 30_000), f"a link to a file: it is saved, whole: {there()}", h.shot)
    link("plan")
    check(until(lambda: len(there()) == 2 and there()[0].startswith("plan")), f"the same again: beside it, not over it: {there()}", h.shot)
    link("name")
    check(until(lambda: "raport ąę #1.txt" in there()), f"by the name the server says: {there()}", h.shot)
    link("up")
    time.sleep(1.5)
    check([f for f in h.work.rglob("*up.txt")] == [f for f in folder.glob("*up.txt")] and len(there()) == 4, f"a name with a way out of the folder stays in it: {there()}", h.shot)
    listed = lambda: subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "download", "list"], env=h.env, capture_output=True, text=True).stdout  # noqa: E731
    check(until(lambda: "raport ąę #1.txt" in listed()), "SIPHON's list in the shell has them too")

    def quiet():                                    # the notices lie over the drawer
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "notifs", "clear"], env=h.env, capture_output=True)
        time.sleep(0.6)

    def row(x):                                     # the newest one's, below the day's name: its words, or one of its buttons
        h.click(*h.place(x, 121))
    words, last, before_last, keep = -300, -20, -55, -87
    quiet()
    h.key("ctrl", "j")
    time.sleep(0.6)
    h.shot("downloads")
    row(words)
    check(until(lambda: opened() == [str(folder / "up.txt")]), f"a press on a row opens the file: {opened()}", h.shot)
    row(before_last)
    check(until(lambda: opened()[-1:] == [str(folder)]), f"and its button the folder: {opened()}", h.shot)

    size = lambda n: sum(f.stat().st_size for f in folder.glob(n + "*"))  # noqa: E731
    link("slow")
    until(lambda: size("slow") > 100_000)
    row(before_last)
    time.sleep(1)
    held = size("slow")
    time.sleep(1.5)
    h.shot("downloads-paused")
    check(0 < held == size("slow") < 2_000_000, f"paused: no more comes ({held}, {size('slow')})", h.shot)
    row(before_last)
    check(until(lambda: "slow.zip" in there() and size("slow") == 2_000_000, 15), f"go on: it comes whole ({size('slow')})", h.shot)
    quiet()
    link("slow")
    time.sleep(1.2)
    row(last)
    check(until(lambda: [k["state"] for k in kept()][:1] == ["cancelled"]) and [n for n in there() if n.startswith("slow")] == ["slow.zip"], f"given up: nothing of it is left: {there()}", h.shot)
    link("cut")
    check(until(lambda: "cut.zip" in there() and size("cut") == 2_000_000, 15) and [k["state"] for k in kept()][:1] == ["done"], f"cut off once in the middle: it is asked for again by itself, and is whole: {there()}", h.shot)
    quiet()
    CUT.append(True)
    link("cut")
    check(until(lambda: [k["state"] for k in kept()][:1] == ["failed"], 25) and "cut (1).zip" not in there(), f"cut off and then no answer ({len(CUT) - 1} times asked): it says so, and is no file that looks whole: {there()}", h.shot)
    h.shot("downloads-failed")
    CUT.clear()
    row(before_last)
    check(until(lambda: "cut (1).zip" in there() and size("cut (1)") == 2_000_000, 15), f"again: this time it is whole: {there()}", h.shot)
    link("program")
    until(lambda: "setup.sh" in there())
    time.sleep(0.6)
    quiet()
    h.shot("downloads-program")
    n = len(opened())
    row(words)
    check(len(opened()) == n and kept()[0]["name"] == "setup.sh" and not kept()[0]["kept"], "a program is not opened by a press on its row", h.shot)
    row(keep)
    check(until(lambda: kept()[0]["kept"]), "keep: it is said to be wanted", h.shot)
    row(words)
    check(len(opened()) == n, "and even then it is not started from here")
    h.key("ctrl", "j")

    n = len(kept())
    h.key("ctrl", "shift", "n")
    if check(until(lambda: h.view(True)), "a private window", h.shot):
        time.sleep(0.8)
        h.key("ctrl", "l")
        h.type(h.site[7:] + "/files")
        h.key("enter")
        h.front("files", True)
        time.sleep(1)
        x, y = h.place(250, 38, True)
        h.click(x + 45, y + 205)
        check(until(lambda: "plan (2).pdf" in there()), f"a file saved from it is in the folder: {there()}", h.shot)
        time.sleep(1)
        check(len(kept()) == n and "plan (2)" not in json.dumps(kept()), "but not in the list that is kept")
        h.key("ctrl", "shift", "w")
    h.stop()
    h.prefs(askWhere=True)
    h.start()
    h.front("files")
    time.sleep(1)
    before = there()
    link("plan")
    check(until(lambda: len(h.views(True)) == 2), "asked where to save: a dialog", h.shot)
    time.sleep(1)
    h.shot("downloads-where")
    h.key("esc")
    time.sleep(1.5)
    check(there() == before and len(h.views(True)) == 1, f"Escape: nothing is saved: {there()}", h.shot)


@contextlib.contextmanager
def silent_server(work):
    """a sound server of the test's own whose only output is a null sink: every device monitor is off, so no card is ever opened"""
    run = work / "pw"
    conf = run / "config/wireplumber/wireplumber.conf.d"
    conf.mkdir(parents=True)
    run.chmod(0o700)
    (conf / "90-test.conf").write_text("wireplumber.profiles = {\n  main = {\n" + "".join(f"    {m} = disabled\n" for m in (
        "monitor.alsa", "monitor.alsa-midi", "monitor.bluez", "monitor.bluez.midi", "monitor.bluez.seat-monitoring", "monitor.v4l2",
        "monitor.libcamera", "support.dbus", "support.reserve-device")) + "  }\n}\n")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PIPEWIRE_", "PULSE_"))}
    env.update(XDG_RUNTIME_DIR=str(run), PIPEWIRE_RUNTIME_DIR=str(run), DBUS_SESSION_BUS_ADDRESS="disabled:", XDG_CONFIG_HOME=str(run / "config"),
               XDG_STATE_HOME=str(run / "state"), PULSE_SERVER=f"unix:{run}/pulse/native")
    procs = []
    try:
        for program, there in (("pipewire", run / "pipewire-0"), ("wireplumber", None), ("pipewire-pulse", run / "pulse/native")):
            procs.append(subprocess.Popen([program], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
            until(lambda: there and there.exists(), 10 if there else 1.5)
        subprocess.run(["pw-cli", "create-node", "adapter", "{ factory.name=support.null-audio-sink node.name=dummy media.class=Audio/Sink object.linger=true audio.position=[FL FR] }"],
                       env=env, capture_output=True, timeout=10)
        time.sleep(1)
        yield env
    finally:
        for proc in reversed(procs):
            proc.terminate()
            proc.wait(5)


def sound(h):
    """a page that sounds: the note at its tab, muted there and by the key. It plays into a null sink, never to a card"""
    NET["loud"] = "<script>addEventListener('mousedown',()=>{const c=new AudioContext(),o=c.createOscillator();o.connect(c.destination);o.start();say('plays')})</script>"
    app = dict(h.app)
    with silent_server(h.work) as pw:
        pactl = lambda *a: subprocess.run(["pactl", *a], env=pw, capture_output=True, text=True, timeout=10).stdout  # noqa: E731
        sinks = [line.split("\t")[1] for line in pactl("list", "short", "sinks").splitlines()]
        cards = pactl("list", "short", "cards").strip()
        if not check(sinks == ["dummy"] and not cards, f"the only output is the test's null sink: {sinks} {cards}"):
            return
        h.app = {**app, "PULSE_SERVER": pw["PULSE_SERVER"], "QTWEBENGINE_CHROMIUM_FLAGS": app["QTWEBENGINE_CHROMIUM_FLAGS"].replace("--mute-audio ", "")}
        try:
            h.seed([h.tab("A"), h.tab("loud", now=True)])
            h.start()
            h.front("loud")
            time.sleep(1)
            spot = [int(v) for v in h.place(249 - 39, 56 + ROW)]             # the note's place in the second row, the lit one

            def note():                             # how many dark points there are where the note is drawn, on the light row
                im = h.shot("sound").convert("L")
                return sum(im.getpixel((x, y)) < 128 for x in range(spot[0] - 9, spot[0] + 10) for y in range(spot[1] - 9, spot[1] + 10))
            none = note()
            h.click(*h.place(500, 400))
            check(until(lambda: ("loud", "plays") in said) and until(lambda: pactl("list", "short", "sink-inputs").strip()), "the page plays", h.shot)
            check(until(lambda: note() > none), f"a note at its tab says so: {none}, {note()}", h.shot)
            plays = note()
            h.shot("sound-plays")
            h.click(*spot)
            check(until(lambda: note() > plays), f"a press on it: struck through, muted: {plays}, {note()}", h.shot)
            h.shot("sound-muted")
            h.key("ctrl", "m")
            check(until(lambda: note() == plays), f"Ctrl+M: it sounds again: {note()}", h.shot)
            h.stop()
        finally:
            h.app = app


def read(h):
    """reading mode and its three looks"""
    h.seed([h.tab("text", now=True)])
    h.start()
    h.front("text")
    time.sleep(0.5)
    x0, y0 = h.place(250, 38)
    ground = lambda tag: h.shot("read-" + tag).getpixel((int(x0) + 25, int(y0) + 420))  # noqa: E731
    near = lambda c, d: max(abs(a - b) for a, b in zip(c, d)) < 14  # noqa: E731
    page = ground("page")
    h.key("ctrl", "alt", "r")
    time.sleep(1)
    desk = ground("desktop")
    check(not near(desk, page), f"Ctrl+Alt+R: the text in the desktop's colours: {page} to {desk}", h.shot)
    right, top = h.place(-1, 38)
    seen = {}
    for dx in range(30, 260, 12):
        h.click(right - dx, top + 28)
        c = ground("look")
        if c not in seen:
            h.shot(f"read-look-{len(seen)}")
        seen[c] = right - dx
        if near(c, (0xf1, 0xea, 0xd9)):
            h.shot("read-paper")
        elif near(c, (0x0c, 0x08, 0x00)) and not near(c, desk) or c[0] > c[2] + 6 and c[0] < 30:
            h.shot("read-amber")
    check(any(near(c, (0xf1, 0xea, 0xd9)) for c in seen), f"the button at the corner: paper {list(seen)}", h.shot)
    check(any(c[0] > c[2] + 6 and c[0] < 30 for c in seen), f"and amber {list(seen)}", h.shot)
    h.click(x0 + 25, y0 + 500)
    h.key("esc")
    time.sleep(0.7)
    check(near(ground("after"), page), "Escape: the page again", h.shot)


def top(h):
    """the tabs above the page"""
    h.prefs(tabs="top")
    h.seed([h.tab("A", now=True), h.tab("B"), h.tab("C")])
    h.start()
    h.front("A")
    time.sleep(0.5)
    im = h.shot("top")
    x, y = h.place(0, 18)
    # the tabs' own upper lines, one after another
    line = int(h.place(0, 5)[1])
    lit = [i for i in range(int(x) + 6, int(x) + 500) if max(im.getpixel((i, line))) > 28 or max(im.getpixel((i, line + 1))) > 28]
    runs = []
    for i in lit:
        if runs and i - runs[-1][1] <= 1:
            runs[-1][1] = i
        else:
            runs.append([i, i])
    tabs = [t for t in runs if t[1] - t[0] > 30]
    if check(len(tabs) >= 3, f"three tabs above the page: {tabs}", h.shot):
        h.click(tabs[1][0] + 12, y)
        check(h.front("B"), f"a press on one shows it: {h.title()}", h.shot)
        h.click(tabs[2][1] - 12, y)
        check(h.holds("A B"), f"its × closes it: {h.held()}", h.shot)
        h.key("ctrl", "tab")
        check(h.front("A"), "Ctrl+Tab goes round")


def two(h):
    """a tab dropped from one window onto another: taken over or refused, never lost"""
    h.file.write_text(json.dumps({"windows": [{"w": 560, "h": 560, "tree": [h.tab("A", now=True), h.tab("B")]}, {"w": 560, "h": 560, "tree": [h.tab("C", now=True), h.tab("D")]}]}))
    h.start(windows=2)
    if not check(len(h.views()) == 2, f"two windows come back: {[v['title'] for v in h.views()]}", h.shot):
        return
    time.sleep(1)
    at = {v["title"][0]: v["geometry"] for v in h.views()}
    for name, to in (("C", 690), ("A", 20)):
        w = next(v for v in h.views() if v["title"][0] == name)
        wl.wayfire_call(h.env, "window-rules/configure-view", {"id": w["id"], "geometry": {"x": to, "y": 80, "width": at[name]["width"], "height": at[name]["height"]}})
    time.sleep(1)
    at = {v["title"][0]: v["geometry"] for v in h.views()}
    h.shot("two")
    a, c = at["A"], at["C"]
    h.drag((a["x"] + 100, a["y"] + 46 + 14 + ROW), (c["x"] + 100, c["y"] + 200), "two-drag")
    time.sleep(3)
    every = " ".join(h.held(i) for i in range(2)).split()
    check(sorted(every) == ["A", "B", "C", "D"], f"every tab is still there, once: {h.held(0)} | {h.held(1)}", h.shot)
    print(f"      (what became of B: {h.held(0)} | {h.held(1)})")


def calls(h):
    h.seed([h.tab("A", now=True)])
    h.start("--open", h.site + "/called")
    check(h.front("called") and h.holds("A called"), f"--open ADDRESS with none running: it starts, with the tabs of last time: {h.held()}", h.shot)
    n = h.call("--open", h.site + "/second")
    check(n == 0 and h.front("second") and len(h.views()) == 1, f"with one running: a tab in it, one window: {h.title()}", h.shot)
    h.call("--open", "zające", "w", "maju")
    check(h.front("found"), f"--open TEXT searches: {h.title()}", h.shot)
    check(until(lambda: "found?q=zaj%C4%85ce" in h.file.read_text() or "found?q=zające" in h.file.read_text()), "for the words as they were given")
    ask = lambda words: json.loads(subprocess.run([*TRAWL, "--find", *words], env=h.app, capture_output=True, text=True, timeout=15).stdout)["found"]  # noqa: E731
    got = ask(["called"])
    check([(g["kind"], g["url"]) for g in got] == [("tab", h.site + "/called")], f"--find WORDS: the open tab: {got}")
    check(h.call("--go", h.site + "/called") == 0 and h.front("called") and h.holds("A called second found"), f"--go ADDRESS: the tab that has it, no new one: {h.held()}", h.shot)
    h.call("--go", h.site + "/gone-to")
    check(h.front("gone-to"), f"and a new one when none has it: {h.title()}", h.shot)
    h.key("ctrl", "w")
    h.call("--go", h.site + "/found?q=zaj%C4%85ce%20w%20maju")
    h.call("--go", "file:///etc/hostname")
    time.sleep(1)
    check("hostname" not in h.title() and "hostname" not in h.file.read_text(), f"a file is not opened from outside: {h.title()}")
    if not h.title().startswith("found"):
        h.key("ctrl", "4")
        h.front("found")
    h.call("--toggle")
    check(until(lambda: not h.views()) is not None and not h.views(), "--toggle hides the one in front", h.shot)
    h.call("--toggle")
    check(until(h.views) and h.front("found"), "and shows it again", h.shot)
    h.call("--private", h.site + "/quiet")
    check(until(lambda: h.view(True)) and h.front("quiet", True), f"--private ADDRESS: a private window: {h.title()}", h.shot)
    h.call("--toggle")
    time.sleep(1)
    check(h.view(True) and h.view() and h.view()["activated"], "--toggle from the private window brings the usual one forward", h.shot)
    h.stop()
    h.start("--toggle")
    check(h.views() and h.front("found"), "--toggle with none running starts it", h.shot)
    h.stop()
    h.start("--private", h.site + "/alone")
    check(ask(["alone"]) == [], "--find does not tell of a private window's")
    check(h.front("alone", True) and len(h.views()) == 1, f"--private with none running: that window alone: {[v['title'] for v in h.views()]}", h.shot)
    h.stop()
    check(h.held().startswith("A called"), f"and the usual tabs are still written down: {h.held()}")


def sign(h):
    """a press on a sign-in field: the list lies right under it, wherever the page is and however large"""
    log = open(h.work / "keyring.log", "w")
    ring = subprocess.Popen([sys.executable, "-c", KEYRING, h.site], env=h.env, stdout=log, stderr=subprocess.STDOUT)
    try:
        if not check(until(lambda: "ready" in (h.work / "keyring.log").read_text()), "the stand-in keyring owns the name on the session's own bus"):
            return
        h.seed([h.tab("sign-A", now=True), h.tab("sign-B")])
        h.start()
        h.front("sign-A")
        until(lambda: said)
        said.clear()
        h.click(*h.place(700, 300))
        got = until(lambda: next((w for p, w in said if p == "sign-A" and w.startswith("press")), None))
        px, py = [float(v) for v in got.split()[1:]]
        x0, y0 = h.at[0] - px, h.at[1] - py                       # the page's corner on the screen
        blue = (0x33, 0x44, 0x55)

        def lies(tag, x0, y0, zoom=1.0, top=200):
            fx, fy = x0 + 40 * zoom, y0 + top * zoom
            h.click(fx + 60, fy + 15 * zoom)
            time.sleep(1)
            im = h.shot("sign-" + tag)
            foot = int(fy + 30 * zoom)
            y = next((y for y in range(foot + 1, min(foot + 60, im.height)) if im.getpixel((int(fx) + 12, y)) not in (blue, (255, 255, 255))), None)
            x = next((x for x in range(int(x0) + 1, int(fx) + 60) if y and im.getpixel((x, y + 6)) != blue), None)
            check(y and x and abs(y - foot) <= 5 and abs(x - fx) <= 3, f"{tag}: the list lies under the field: the field's lower left is {fx:.0f},{foot}, the list's corner {x},{y}", h.shot)
            return y

        lies("plain", x0, y0)
        check("gave" not in (h.work / "keyring.log").read_text(), "no password was asked for yet")
        said.clear()
        h.key("down")
        h.key("enter")
        ok = until(lambda: ("sign-A", "typed u ada") in said and ("sign-A", "typed p word-of-ada") in said)
        check(ok or ("sign-A", "typed u grace") in said, f"a name picked with the keys fills both fields: {said}", h.shot)
        check(not [w for _, w in said if w in ("key ArrowDown", "key Enter")], f"and the page does not see those keys: {said}")
        h.click(x0 + 100, y0 + 215)
        time.sleep(1)
        said.clear()
        h.key("esc")
        time.sleep(0.5)
        check(h.shot("sign-shut").getpixel((int(x0) + 52, int(y0) + 240)) == blue and not said, f"Escape closes the list, and is the list's: {said}", h.shot)
        # the field at the foot of the page: there is no room under it
        h.click(*h.place(700, 300))
        said.clear()
        bottom = h.shot("sign-foot")
        white = [y for y in range(int(y0) + 300, bottom.height) if bottom.getpixel((int(x0) + 200, y)) != blue]     # dark on a dark desktop
        if check(white, "the form at the foot of the page is on the screen", h.shot):
            h.click(x0 + 100, white[0] + 15)
            time.sleep(1)
            im = h.shot("sign-low")
            over = [y for y in range(int(y0) + 300, white[0]) if im.getpixel((int(x0) + 52, y)) != blue]
            check(over and white[0] - over[-1] <= 5, f"no room under it: the list lies over the field ({over[:1]} to {over[-1:]}, the field from {white[0]})", h.shot)
        h.key("esc")
        for _ in range(3):
            h.key("ctrl", "=")
        time.sleep(1)
        lies("larger", x0, y0, 1.3)
        h.key("esc")
        h.key("ctrl", "0")
        time.sleep(0.6)
        h.key("ctrl", "2")
        h.front("sign-B")
        h.key("ctrl", "1")
        h.key("ctrl", "shift", "e")                             # A left, B right
        time.sleep(1.5)
        im = h.shot("sign-pair")
        row = [im.getpixel((x, int(y0) + 180)) == blue for x in range(im.width)]
        gap = next(x for x in range(int(x0) + 100, im.width) if not row[x])
        right = next(x for x in range(gap, im.width) if row[x])
        lies("left of two", x0, y0)
        h.key("esc")
        lies("right of two", right, y0)
        check(h.front("sign-B"), f"the page pressed is the one in front: {h.title()}")
        said.clear()
        h.click(right + 100, y0 + 252)                           # the first name in the list, with the pointer
        check(until(lambda: any(p == "sign-B" and w.startswith("typed p word-of-") for p, w in said)) and not any(p == "sign-A" and w.startswith("typed") for p, w in said), f"a name pressed there fills that page and not the other: {said}", h.shot)
        said.clear()
        h.click(right + 300, y0 + 400)
        time.sleep(0.5)
        check(h.shot("sign-away").getpixel((int(right) + 52, int(y0) + 240)) == blue, "a press elsewhere: no list", h.shot)
    finally:
        ring.terminate()
        ring.wait(5)
        log.close()


def bring(h):
    """bookmarks of another browser, by the drawer's own row"""
    other = h.work / "home/.config/chromium/Default"
    other.mkdir(parents=True, exist_ok=True)
    shutil.copytree(h.work / "home/.config/chromium", h.work / "config/chromium", dirs_exist_ok=True)
    marks = {"roots": {"bookmark_bar": {"type": "folder", "name": "bar", "children": [{"type": "url", "name": n, "url": f"{h.site}/{n}"} for n in ("kept-one", "kept-two")]},
                       "other": {"type": "folder", "name": "other", "children": []}}, "version": 1}
    for d in (other, h.work / "config/chromium/Default"):
        (d / "Bookmarks").write_text(json.dumps(marks))
    h.seed([h.tab("A", now=True)])
    h.start()
    h.front("A")
    h.key("ctrl", "l")
    h.type("> bring book")
    h.key("enter")
    time.sleep(1)
    h.shot("bring")
    x, y = h.place(-60, 0)
    file = h.work / "config/dragnet/bookmarks.txt"
    for step in range(100, 260, 14):                             # the row's "bring over" is somewhere at the right
        h.click(x, y + step)
        if file.exists() and "kept-one" in file.read_text():
            break
    check(file.exists() and "kept-two" in file.read_text(), "the other browser's bookmarks are brought over", h.shot)
    h.shot("brought")
    h.key("esc")
    h.key("ctrl", "l")
    h.type("kept-t")
    h.shot("brought-field")
    h.key("down")
    h.key("enter")
    check(h.front("kept-two"), f"and the field offers them: {h.title()}", h.shot)


def screens(h):
    """two screens, the second at 150 %: the window goes there, and all of it that opens opens there"""
    ids = {o["name"]: i for i, o in h.screens().items()}
    if not check(len(ids) == 2, f"two screens: {ids}"):
        return
    other = ids["HEADLESS-2"]

    def look(name, tag=""):
        f = SHOTS / f"trawl-screens-{tag or name[-1]}.png"
        subprocess.run(["grim", "-o", name, str(f)], env=h.env)
        return Image.open(f).convert("RGB")

    def changed(a, b):                               # how many points differ below the bar
        d = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 24 else 0)
        return d.crop((0, 60, d.width, d.height - 60)).histogram()[255]

    def opens(what, tag, do, close=("esc",)):
        """it shows on the second screen and leaves the first as it was"""
        one, two = look("HEADLESS-1"), look("HEADLESS-2")
        do()
        time.sleep(0.8)
        here, there = changed(two, look("HEADLESS-2", tag)), changed(one, look("HEADLESS-1", tag + "-first"))
        check(here > 3000 and there < 1500, f"{what}: on the window's screen, not on the first ({here}, {there})")
        if close:
            h.key(*close)
            time.sleep(0.6)
    size = lambda: h.view()["geometry"]  # noqa: E731
    h.seed([h.tab("A", now=True), h.tab("B")])
    h.start()
    h.front("A")
    wl.wayfire_call(h.env, "window-rules/configure-view", {"id": h.view()["id"], "output_id": other, "geometry": {"x": 20, "y": 50, "width": 800, "height": 380}})
    if not check(until(lambda: h.view()["output-id"] == other), f"the window goes to the second screen: {h.view()['output-id']} {size()}"):
        return
    time.sleep(1.5)
    said.clear()
    x, y = h.place(250, 38)
    h.click(x + 300, y + 200)
    pressed = until(lambda: [w for n, w in said if n == "A" and w.startswith("press")])
    got = [int(v) for v in pressed[0].split()[1:]] if pressed else []
    check(got and abs(got[0] - 300) < 4 and abs(got[1] - 200) < 4, f"a press lands where the pointer is: {got}")
    look("HEADLESS-2", "window")
    opens("Ctrl+L", "field", lambda: h.key("ctrl", "l"))
    opens("a tab's menu", "tabmenu", lambda: h.click(*h.place(100, 52), which="BTN_RIGHT"))
    opens("the page's menu", "pagemenu", lambda: h.click(x + 480, y + 300, which="BTN_RIGHT"))
    opens("the main menu", "menu", lambda: h.click(*h.place(-143, 18)))
    before = size()
    said.clear()
    h.click(x + 300, y + 250, times=2)
    o = h.screens()[other]["geometry"]
    check(until(lambda: size()["width"] >= o["width"] - 1 and size()["height"] >= o["height"] - 1) and h.view()["output-id"] == other, f"full screen fills the second screen: {size()} of {o}")
    time.sleep(1)
    look("HEADLESS-2", "full")
    h.key("esc")
    check(until(lambda: size() == before) and h.view()["output-id"] == other, f"and back to its place there: {size()}, {before}")
    time.sleep(0.6)
    h.key("ctrl", "o")
    dialog = lambda: [v for v in h.views(True) if v["id"] != h.view()["id"]]  # noqa: E731
    check(until(dialog) and dialog()[0]["output-id"] == other, f"the open dialog is on the window's screen: {[(v['output-id'], v['geometry']) for v in dialog()]}")
    time.sleep(1)
    look("HEADLESS-2", "dialog")
    g = dialog()[0]["geometry"] if dialog() else {"x": -1, "y": -1, "width": 0, "height": 0}
    check(g["x"] >= 0 and g["y"] >= 0 and g["x"] + g["width"] <= o["width"] and g["y"] + g["height"] <= o["height"], f"and all of it is to be seen: {g}")
    h.key("esc")
    until(lambda: not dialog())
    h.key("ctrl", "n")
    check(until(lambda: len(h.views()) == 2) and {v["output-id"] for v in h.views()} == {other}, f"a new window opens beside it, on the same screen: {[(v['output-id'], v['geometry']) for v in h.views()]}")
    time.sleep(1)
    look("HEADLESS-2", "two-windows")


# parts that need a session with two screens
WIDE = [screens]
SECOND = "[output:HEADLESS-2]\nmode = 1280x720@60000\nposition = 1280,0\nscale = 1.5\n"
ALL = [first, tree, keys, buttons, full, pair, dialogs, private, again, sign, notes, bring, port, years, small, news, downloads, sound, read, top, two, calls]


def main():
    chosen = [f for f in ALL + WIDE if not sys.argv[1:] or f.__name__ in sys.argv[1:]]
    SHOTS.mkdir(parents=True, exist_ok=True)
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Pages)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    for parts, more in (([f for f in chosen if f not in WIDE], {}), ([f for f in chosen if f in WIDE], {"outputs": 2, "ini_extra": SECOND})):
        if parts:
            run(parts, httpd.server_address[1], more)
    httpd.shutdown()
    print("TRAWL by hand: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


def run(parts, port, more):
    with session("GHOST", extra={"config.crtEffects": False}, plugins_extra=("stipc",), **more) as env:
        h = Hand(env, port)
        for part in parts:
            print(f"-- {part.__name__}", flush=True)
            said.clear()
            try:
                part(h)
            except Exception as error:                  # one part broken does not hide the rest
                check(False, f"{part.__name__}: {type(error).__name__}: {error}", h.shot)
            check(h.stop(), "it ends when told to")
            h.prefs()                                   # what the part had set, and what TRAWL wrote of it, is forgotten
        log = [x for x in (h.work / "trawl.log").read_text(errors="replace").splitlines() if any(k in x for k in ("ASSERT", "Segmentation", "QObject::", "QLayout", "terminate called"))]
        check(not log, "nothing odd in its log" + "".join("\n      " + x for x in log[:5]))
        shutil.copy(h.work / "trawl.log", SHOTS / "trawl.log")


if __name__ == "__main__":
    sys.exit(main())
