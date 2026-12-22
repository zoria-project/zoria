#!/usr/bin/env python3
"""Answering from a notification (ROADMAP 213, services/Notifs.qml), in private sessions (Wayfire, then Hyprland): a stand-in for Telegram on the
session's own bus gets the text that was typed on the card; a stand-in for Vesktop's window gets it put in and never an Enter,
and a window that is not Vesktop's gets nothing. Nothing reaches your desktop, your bus or your programs.

    python3 tests/notif_reply.py [wayfire:PRESET | hyprland:PRESET | history ...]
"""
import json
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"

SENDER = r'''
import json, sys, threading
import dbus, dbus.mainloop.glib
from gi.repository import GLib
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
n = dbus.Interface(bus.get_object("org.freedesktop.Notifications", "/org/freedesktop/Notifications"), "org.freedesktop.Notifications")
def say(*a): print(json.dumps([str(x) if isinstance(x, str) else int(x) if isinstance(x, int) else x for x in a]), flush=True)
for name in ("NotificationReplied", "NotificationClosed", "ActionInvoked"):
    bus.add_signal_receiver(lambda *a, name=name: say(name, *a), name, "org.freedesktop.Notifications")
def line(raw):
    c = json.loads(raw)
    if c[0] == "notify":
        say("id", c[1], n.Notify(c[2], 0, "", c[3], c[4], dbus.Array(c[5], signature="s"), dbus.Dictionary({k: v for k, v in c[6].items()}, signature="sv"), 0))
    elif c[0] == "close": n.CloseNotification(dbus.UInt32(c[1]))
    elif c[0] == "caps": say("caps", " ".join(n.GetCapabilities()))
    return False
threading.Thread(target=lambda: [GLib.idle_add(line, r) for r in sys.stdin], daemon=True).start()
say("ready")
GLib.MainLoop().run()
'''

WINDOW = r'''
import sys
from PySide6.QtWidgets import QApplication, QTextEdit
app = QApplication(sys.argv[:1])
app.setDesktopFileName(sys.argv[1])
class Edit(QTextEdit):
    enters = 0
    def keyPressEvent(self, e):
        if e.key() in (0x01000004, 0x01000005): Edit.enters += 1
        super().keyPressEvent(e); save()
def save(): open(sys.argv[2], "w").write(f"{Edit.enters}\n{w.toPlainText()}")
w = Edit(); w.setWindowTitle(sys.argv[1]); w.resize(500, 300); w.textChanged.connect(save); w.show(); save()
app.exec()
'''


class Sender:
    """a program on the session's bus that sends notices and hears what comes back"""

    def __init__(self, env):
        self.p = subprocess.Popen([sys.executable, "-c", SENDER], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        self.heard = []
        threading.Thread(target=lambda: [self.heard.append(json.loads(x)) for x in self.p.stdout], daemon=True).start()
        self.wait(lambda h: h[0] == "ready")

    def wait(self, want, seconds=6):
        end = time.time() + seconds
        while time.time() < end:
            for h in list(self.heard):
                if want(h):
                    return h
            time.sleep(0.05)
        return None

    def do(self, *c):
        self.p.stdin.write(json.dumps(c) + "\n")

    def notify(self, tag, app, title, body, actions, hints=None):
        self.do("notify", tag, app, title, body, actions, hints or {})
        h = self.wait(lambda h: h[0] == "id" and h[1] == tag)
        return h[2] if h else 0


def case(preset, compositor):
    hypr = compositor == "hyprland"
    if hypr:
        from hsession import session
    else:
        from wsession import session
    out, fails = [], []

    def check(ok, what):
        out.append(("ok    " if ok else "FAIL  ") + f"{preset}, {compositor}: {what}")
        if not ok:
            fails.append(what)
        return ok

    telegram = ["default", "Open", "inline-reply", "Reply", "mail-mark-read", "Mark as read"]
    with session(preset, **({"plugins_extra": ("stipc",)} if compositor == "wayfire" else {})) as env:
        work = Path(tempfile.mkdtemp(prefix="zoria-reply-"))
        started = []

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def state():
            return json.loads(ipc("notifs", "replies") or "{}")

        def until(want, seconds=6):
            end = time.time() + seconds
            while time.time() < end:
                if want():
                    return True
                time.sleep(0.15)
            return want()

        def wf(method, data):
            return subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, text=True).stdout

        def click(x, y):
            if compositor != "wayfire":          # only Wayfire's test plugin has a pointer
                return
            wf("stipc/move_cursor", {"x": x, "y": y})
            time.sleep(0.3)
            for mode in ("press", "release"):
                wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
                time.sleep(0.08)

        def type_(*a):
            subprocess.run(["wtype", *a], env=env, timeout=20)
            time.sleep(0.25)

        def shot(tag):
            SHOTS.mkdir(parents=True, exist_ok=True)
            subprocess.run(["grim", str(SHOTS / f"reply-{preset}-{tag}.png")], env=env)

        def window(app, name):
            f = work / name
            started.append(subprocess.Popen([sys.executable, "-c", WINDOW, app, str(f)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
            until(f.exists, 15)
            time.sleep(0.8)
            return lambda: f.read_text().split("\n", 1)

        try:
            # a keyboard that stays, as a real one does: Hyprland drops the focus when the seat's only one (each wtype) goes
            started.append(subprocess.Popen(["wtype", "-s", "600000"], env=env))
            time.sleep(2)
            tg = Sender(env)
            started.append(tg.p)
            tg.do("caps")
            caps = tg.wait(lambda h: h[0] == "caps")
            check(caps and "inline-reply" in caps[1].split(), "programs are told that answers are taken")
            other = window("other-program", "other.txt")

            a = tg.notify("a", "Telegram Desktop", "Ada", "Will you be there at eight?", telegram)
            if compositor == "wayfire":
                time.sleep(0.8)
                click(902, 614)             # STANDARD: the one card above the bar, its first button
                check(until(lambda: state()["writing"] == "telegram desktop", 3), "a click on REPLY opens its field")
                time.sleep(0.5)
                type_("-k", "Escape")
                wf("stipc/move_cursor", {"x": 200, "y": 300})      # a card under the pointer stays
            b = tg.notify("b", "Backup", "Done", "nothing to answer", ["default", "Open"])
            time.sleep(0.8)
            check(sorted(state().get("takes", [])) == [False, True], "only the one that takes an answer has REPLY")
            shot("notice")
            check(ipc("notifs", "reply", "telegram desktop") == "telegram desktop", "its field opens")
            time.sleep(0.7)
            type_("Tak, będę")
            check(state()["draft"] == "Tak, będę", "what is typed goes in: " + state()["draft"])
            type_("-M", "shift", "-k", "Return", "-m", "shift")
            type_("o ósmej")
            check(state()["draft"] == "Tak, będę\no ósmej", "Shift+Enter starts a line: " + repr(state()["draft"]))
            shot("writing")
            for i in range(3):          # others arrive meanwhile: it stays, with its text and the keyboard
                tg.notify(f"n{i}", f"Noise{i}", "Another one", "text", [])
            time.sleep(0.5)
            type_("!")
            check(state()["draft"].endswith("!"), "others arriving do not take the keyboard")
            time.sleep(7)
            check(state()["writing"] == "telegram desktop" and "telegram desktop" in ipc("notifs", "popups"), "it does not run out while it is written")
            type_("-k", "Escape")
            check(state()["writing"] == "", "Esc closes the field")
            ipc("notifs", "reply", "telegram desktop")
            time.sleep(0.7)
            check(state()["draft"] == "Tak, będę\no ósmej!", "and the text is still there")
            type_("-k", "Return")
            got = tg.wait(lambda h: h[0] == "NotificationReplied")
            check(got and got[1:] == [a, "Tak, będę\no ósmej!"], f"the program gets it, whole: {got}")
            check(any(x["mode"] == "sent" for x in state()["left"]), "the card says it was sent")
            shot("sent")
            check(until(lambda: not state()["left"], 8), "and goes by itself")
            check(other() == ["0", ""], "none of it went to the window beneath")
            type_("x")
            check(until(lambda: other()[1] == "x"), "which has the keyboard again")

            # a click elsewhere
            c = tg.notify("c", "Telegram Desktop", "Bo", "hm", telegram)
            ipc("notifs", "reply", "telegram desktop")
            time.sleep(0.8)
            type_("half")
            click(500, 400)
            time.sleep(0.4)
            type_("y")
            check(state()["draft"] == ("half" if compositor == "wayfire" else "halfy") and until(lambda: ("y" in other()[1]) == (compositor == "wayfire")), f"a click elsewhere takes the keyboard there, the text stays: {state()['draft']!r}, {other()!r}")
            # taken back by the program (read on the phone) before it was sent
            tg.do("close", c)
            check(until(lambda: any(x["mode"] == "lost" and x["text"].startswith("half") for x in state()["left"])), "a notice taken back leaves the text")
            shot("lost")
            check(not [h for h in tg.heard if h[0] == "NotificationReplied" and h[1] == c], "and nothing was sent")
            d = tg.notify("d", "Telegram Desktop", "Cy", "empty?", telegram)
            ipc("notifs", "reply", "telegram desktop")
            time.sleep(0.7)
            type_("-k", "Return")
            check(state()["writing"] == "telegram desktop" and not [h for h in tg.heard if h[0] == "NotificationReplied" and h[1] == d], "an empty answer is not sent")
            type_("-k", "Escape")

            # Vesktop: opened with the text put in
            # not running at first: nothing is typed anywhere, the text is in the clipboard
            before = other()
            tg.notify("v0", "Vesktop", "Eve (#general)", "hey", ["default", "View"], {"desktop-entry": "vesktop"})
            ipc("notifs", "reply", "vesktop")
            time.sleep(0.7)
            type_("for Eve")
            type_("-k", "Return")
            check(until(lambda: any(x["mode"] == "copied" for x in state()["left"]), 8), "no window came: copied, and it says so")
            check(other() == before, f"nothing was typed into another program: {other()!r}")
            clip = subprocess.run(["wl-paste", "-n"], env=env, capture_output=True, text=True, timeout=10).stdout
            check(clip == "for Eve", f"the clipboard has it: {clip!r}")
            chat = window("vesktop", "chat.txt")
            click(500, 400)
            v = tg.notify("v1", "Vesktop", "Eve (#general)", "did you see it?", ["default", "View"], {"desktop-entry": "vesktop"})
            ipc("notifs", "reply", "vesktop")
            time.sleep(0.7)
            shot("vesktop")
            type_("yes, jutro")
            type_("-M", "shift", "-k", "Return", "-m", "shift")
            type_("naprawdę")
            type_("-k", "Return")
            check(tg.wait(lambda h: h[0] == "ActionInvoked" and h[1:] == [v, "default"]), "its conversation is asked for")
            check(until(lambda: chat()[1] == "yes, jutro\nnaprawdę", 8), f"the text is in its window: {chat()!r}, {state()['left']}")
            check(chat()[0] == "0", "and no Enter was pressed")
            check(until(lambda: any(x["mode"] == "opened" for x in state()["left"])), "the card says to send it there")
            shot("opened")

            for i in range(5):
                tg.notify(f"m{i}", f"More{i}", "Another one", "text", [])
            time.sleep(0.4)
            check(any(x["mode"] == "lost" for x in state()["left"]), "newer notices do not push out a text that was not sent")

            # from the history, in the open sidebar
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "notifs", "clear"], env=env, capture_output=True)
            tg.notify("h", "Telegram Desktop", "Di", "from the list", telegram)
            ipc("control", "toggle")
            time.sleep(1.5)
            shot("sidebar")
        finally:
            for p in started:
                p.terminate()
            shutil.rmtree(work, ignore_errors=True)
    log = (SHOTS / ("session.log" if hypr else "wsession.log")).read_text(errors="replace")      # the session leaves its log there
    bad = [x for x in log.splitlines() if any(f in x for f in ("Notif", "ReplyField", "ReceiptCard", "Popups.qml")) and any(k in x for k in ("rror", "WARN", "loop", "undefined"))]
    check(not bad, "no QML warning" + "".join("\n      " + x for x in bad[:6]))
    return out, fails


def history():
    """a tall screen, the open sidebar: REPLY clicked in the history, on a notice with no other button (Vesktop's too)"""
    from wsession import session
    out, fails = [], []
    with session("STANDARD", plugins_extra=("stipc",), ini_extra="[output:HEADLESS-1]\nmode = 1280x1300@60000") as env:
        def check(ok, what):
            out.append(("ok    " if ok else "FAIL  ") + "history: " + what)
            if not ok:
                fails.append(what)

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def click(x, y):
            for method, data in (("move_cursor", {"x": x, "y": y}), ("feed_button", {"combo": "BTN_LEFT", "mode": "press"}), ("feed_button", {"combo": "BTN_LEFT", "mode": "release"})):
                subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", "stipc/" + method, json.dumps(data)], env=env, capture_output=True)
                time.sleep(0.2)

        def shot(tag):
            SHOTS.mkdir(parents=True, exist_ok=True)
            subprocess.run(["grim", str(SHOTS / f"reply-history-{tag}.png")], env=env)

        time.sleep(2)
        tg = Sender(env)
        try:
            v = tg.notify("v", "Vesktop", "Eve", "a notice whose only button is REPLY", ["default", "View"], {"desktop-entry": "vesktop"})
            time.sleep(0.8)
            click(902, 1194)
            check(json.loads(ipc("notifs", "replies"))["writing"] == "vesktop", "REPLY is on a card with no other button")
            shot("only")
            ipc("notifs", "clear")
            n = tg.notify("h", "Telegram Desktop", "Di", "from the list", ["default", "Open", "inline-reply", "Reply"])
            ipc("control", "toggle")
            time.sleep(1.5)
            click(1213, 677)            # the group opens
            time.sleep(0.8)
            click(916, 782)             # REPLY on its card
            time.sleep(0.8)
            subprocess.run(["wtype", "z listy, ąę"], env=env, timeout=20)
            time.sleep(0.4)
            check(json.loads(ipc("notifs", "replies"))["draft"] == "z listy, ąę", "the history's card takes the text")
            shot("writing")
            subprocess.run(["wtype", "-k", "Return"], env=env, timeout=20)
            got = tg.wait(lambda h: h[0] == "NotificationReplied")
            check(got and got[1:] == [n, "z listy, ąę"], f"and the program gets it: {got}")
            time.sleep(0.5)
            shot("sent")
        finally:
            tg.p.terminate()
    return out, fails


def main():
    runs = [tuple(reversed(a.split(":"))) for a in sys.argv[1:] or ["wayfire:STANDARD", "history", "hyprland:PORCELAIN"]]
    bad = 0
    with ThreadPoolExecutor(1) as pool:          # one compositor session at a time
        for out, fails in pool.map(lambda r: case(*r) if len(r) == 2 else history(), runs):
            print("\n".join(out), flush=True)
            bad += len(fails)
    print("PASS" if not bad else f"FAIL ({bad})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
