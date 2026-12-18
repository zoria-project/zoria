#!/usr/bin/env python3
"""CART's gamepad: reads every game controller under /dev/input (python-evdev) and prints one word a press, which the
shell turns into the same moves as the keys (services/Cart.qml). It runs only while CART is open and only reads.

    up down left right      the D-pad, or the left stick pushed past half way (repeats while held)
    accept back             the bottom and the right face buttons (A / B on most pads, cross / circle on others)
    x y                     the left and the top face buttons
    prev next               the shoulder buttons: the pivot before and after
    menu select             start (menu; on the keyboard on screen: done) and select (the quick menu)
    leave guidelong         the guide button: a short press leaves, a long one (0.8 s) asks to sleep or opens the quick menu

Besides the words, lines the shell keeps for itself (Open work 7.7):

    pad NAME / unpad        a controller came / the last one went (the keys are trusted again)
    hold 1 / hold 0         something on a pad is held / nothing is: a key that arrives meanwhile is Steam's echo of the
                            pad (Steam Input's desktop layout) and CART drops it, so one press never moves twice
    wake enabled|disabled|blocked|unknown   whether the pad's USB port may wake the machine (/sys/.../power/wakeup);
                            blocked: the port may, its USB host controller may not (integrations/udev/70-zoria-pad-wake.rules)
    resumed                 the machine slept and woke: every pad was closed and opened again

One source only: Steam's own virtual pad (a uinput device under /sys/devices/virtual) is read only while no real pad
is there, and the same word from two pads within 60 ms counts once.

Controllers plugged in later are picked up within two seconds. Without python-evdev, or with no permission to read
/dev/input (the "input" group), it prints "nopad" once and ends: the keys still work.

    pad.py --guide              while CART is closed (config.cartPadGuide, Open work 7.7): only a short press of the guide
                                button, printed as "guide", which opens CART from the desktop; nothing else is printed

    REVISH_CART_PAD_STUB=FILE   a pretend pad for the tests: while FILE exists it is a pad named "Stub Pad", and every
                                line appended to it is printed once, as is (a word, or "hold 1" / "hold 0")
"""
import os
import select
import sys
import time

try:
    import evdev
    from evdev import ecodes as e
except ImportError:
    evdev = e = None

WORDS = ("up", "down", "left", "right")
REPEAT_FIRST, REPEAT_NEXT = 0.42, 0.14
GUIDE_LONG = 0.8
SAME_WORD = 0.06
GUIDE = sys.argv[1:] == ["--guide"]


def say(word):
    if GUIDE:                                    # the desktop listens for the guide button alone
        if word != "leave":
            return
        word = "guide"
    print(word, flush=True)


# Pads whose drivers report the face buttons by their Xbox names (xpad, xone, hid-steam, Steam's virtual pad): the
# X button arrives as BTN_X, which the kernel spells BTN_NORTH, though X sits on the left; Y arrives as BTN_WEST.
# PlayStation and Nintendo drivers report by position. CART's words follow the button's place: west is "x".
NAMED_DRIVERS = ("xpad", "xone", "hid-steam", "steam", "microsoft")
NAMED_VENDORS = (0x045E, 0x28DE)        # Microsoft, Valve


def named_layout(dev):
    """True when the pad reports X/Y by name (BTN_X = north) rather than by place."""
    info = getattr(dev, "info", None)
    if info is not None and getattr(info, "vendor", None) in NAMED_VENDORS:
        return True
    path = getattr(dev, "path", "")
    if not path:
        return False
    d = sys_device(path)
    while d.startswith("/sys/devices/") and d != "/sys/devices":
        drv = os.path.join(d, "driver")
        if os.path.islink(drv) and os.path.basename(os.path.realpath(drv)) in NAMED_DRIVERS:
            return True
        d = os.path.dirname(d)
    return False


def buttons(named=False):
    west, north = ("y", "x") if named else ("x", "y")
    return {
        e.BTN_SOUTH: "accept", e.BTN_EAST: "back", e.BTN_WEST: west, e.BTN_NORTH: north,
        e.BTN_TL: "prev", e.BTN_TR: "next", e.BTN_START: "menu", e.BTN_SELECT: "select",
        e.BTN_DPAD_UP: "up", e.BTN_DPAD_DOWN: "down", e.BTN_DPAD_LEFT: "left", e.BTN_DPAD_RIGHT: "right",
    }


def is_pad(dev):
    keys = dev.capabilities().get(e.EV_KEY, [])
    return e.BTN_SOUTH in keys or e.BTN_GAMEPAD in keys


def sys_device(path, sysfs="/sys"):
    """/dev/input/eventN -> its device folder under /sys/devices."""
    return os.path.realpath(f"{sysfs}/class/input/{os.path.basename(path)}/device")


def is_virtual(path, name=""):
    """A uinput device: Steam Input's virtual pad (or any made-up one), not a controller in your hand."""
    return "/devices/virtual/" in sys_device(path) or "steam virtual" in name.lower()


def read_wakeup(d):
    try:
        with open(os.path.join(d, "power/wakeup")) as f:
            return f.read().strip()
    except OSError:
        return ""


def wake_state(path, sysfs="/sys"):
    """Whether the USB device the pad hangs on may wake the machine: the nearest power/wakeup up the tree. "blocked"
    when it may but the USB host controller above it (a PCI device of class 0x0c03xx) may not."""
    top = os.path.realpath(sysfs) + "/devices"
    d = sys_device(path, sysfs)
    if "/bluetooth/" in d:                       # the USB device above is the Bluetooth adapter, not the pad
        return "unknown"
    while d.startswith(top + "/"):
        if os.path.isfile(os.path.join(d, "idVendor")) and os.path.isfile(os.path.join(d, "power/wakeup")):
            state = read_wakeup(d) or "unknown"
            if state != "enabled":
                return state
            up = os.path.dirname(d)
            while up.startswith(top + "/"):
                try:
                    with open(os.path.join(up, "class")) as f:
                        pci = f.read().strip().startswith("0x0c03")
                except OSError:
                    pci = False
                if pci:
                    return "blocked" if read_wakeup(up) == "disabled" else "enabled"
                up = os.path.dirname(up)
            return "enabled"
        d = os.path.dirname(d)
    return "unknown"


class Pad:
    def __init__(self, dev, out=say, clock=time.monotonic):
        self.dev = dev
        self.out = out
        self.clock = clock
        self.map = buttons(named_layout(dev))
        self.ranges = {}
        for code, info in dev.capabilities(absinfo=True).get(e.EV_ABS, []):
            self.ranges[code] = (info.min, info.max)
        self.held = {}          # direction -> next repeat time
        self.pressed = set()    # buttons down (not the directions)
        self.guide_at = None    # when the guide button went down; None once the long press was said

    def busy(self):
        return bool(self.held or self.pressed)

    def norm(self, code, value):
        lo, hi = self.ranges.get(code, (-1, 1))
        if hi == lo:
            return 0.0
        return (2.0 * (value - lo) / (hi - lo)) - 1.0

    def direction(self, name, on):
        if on and name not in self.held:
            self.out(name)
            self.held[name] = self.clock() + REPEAT_FIRST
        elif not on:
            self.held.pop(name, None)

    def event(self, ev):
        if ev.type == e.EV_KEY and ev.code == e.BTN_MODE:
            if ev.value == 1:
                self.pressed.add(ev.code)
                self.guide_at = self.clock()
            elif ev.value == 0:
                self.pressed.discard(ev.code)
                if self.guide_at is not None:
                    self.out("leave")
                self.guide_at = None
        elif ev.type == e.EV_KEY and ev.code in self.map:
            word = self.map[ev.code]
            if word in WORDS:
                self.direction(word, ev.value != 0)
            elif ev.value == 1:
                self.pressed.add(ev.code)
                self.out(word)
            elif ev.value == 0:
                self.pressed.discard(ev.code)
        elif ev.type == e.EV_ABS:
            if ev.code == e.ABS_HAT0X:
                self.direction("left", ev.value < 0)
                self.direction("right", ev.value > 0)
            elif ev.code == e.ABS_HAT0Y:
                self.direction("up", ev.value < 0)
                self.direction("down", ev.value > 0)
            elif ev.code in (e.ABS_X, e.ABS_Y):
                v = self.norm(ev.code, ev.value)
                a, b = ("left", "right") if ev.code == e.ABS_X else ("up", "down")
                self.direction(a, v < -0.5)
                self.direction(b, v > 0.5)

    def repeat(self, now):
        for name, at in list(self.held.items()):
            if now >= at:
                self.out(name)
                self.held[name] = now + REPEAT_NEXT
        if self.guide_at is not None and now - self.guide_at >= GUIDE_LONG:
            self.guide_at = None
            self.out("guidelong")


class Words:
    """What reaches the shell: one word for a press however many pads saw it, and hold 1 / hold 0 as the pads go busy."""
    def __init__(self, out=say, clock=time.monotonic):
        self.out, self.clock = out, clock
        self.last = ("", 0.0, None)
        self.busy = False

    def word(self, w, source=None):
        now = self.clock()
        lw, lt, ls = self.last
        if w == lw and source != ls and now - lt < SAME_WORD:
            return
        self.last = (w, now, source)
        self.out(w)

    def hold(self, busy):
        if busy != self.busy:
            self.busy = busy
            self.out("hold 1" if busy else "hold 0")


def boot_offset():
    try:
        return time.clock_gettime(time.CLOCK_BOOTTIME) - time.monotonic()
    except (AttributeError, OSError):
        return 0.0


def stub(path):
    """The tests' pretend pad (REVISH_CART_PAD_STUB). How far it has read is kept in FILE.read, so a pad.py that starts
    again (CART opened again, or the shell reloaded) goes on where the last one stopped: nothing is said twice and
    nothing written in the last seconds is lost; older lines are skipped. A file that appears anew is read from its start."""
    mark = path + ".read"
    there, pos = False, 0
    while True:
        if os.path.exists(path):
            if not there:
                there = True
                try:
                    pos = int(open(mark).read().strip() or 0)
                except (OSError, ValueError):
                    pos = 0
                if pos > os.path.getsize(path):
                    pos = 0
                elif time.time() - os.path.getmtime(path) > 5:     # words left over from long ago (CART was closed): not now
                    pos = os.path.getsize(path)
                say("pad Stub Pad")
                say("wake unknown")
            with open(path) as f:
                f.seek(pos)
                chunk = f.read()
            done = chunk.rfind("\n") + 1                  # whole lines only; a line half written waits
            if done:
                pos += len(chunk[:done].encode())
                with open(mark, "w") as f:
                    f.write(str(pos))
                for line in chunk[:done].splitlines():
                    if line.strip():
                        say(line.strip())
        elif there:
            there = False
            try:
                os.unlink(mark)
            except OSError:
                pass
            say("unpad")
        time.sleep(0.05)


def main():
    if os.environ.get("REVISH_CART_PAD_STUB"):
        stub(os.environ["REVISH_CART_PAD_STUB"])
        return
    if evdev is None:
        say("nopad")
        return
    words = Words()
    pads, last_scan, offset, had = {}, 0.0, boot_offset(), False
    while True:
        now = time.monotonic()
        off = boot_offset()
        if abs(off - offset) > 2.0:              # the machine slept: the old handles may be dead, open them all again
            offset = off
            for p in pads.values():
                try:
                    p.dev.close()
                except OSError:
                    pass
            pads, last_scan = {}, 0.0
            say("resumed")
        if now - last_scan > 2.0:
            last_scan = now
            for path in evdev.list_devices():
                if path in pads:
                    continue
                try:
                    dev = evdev.InputDevice(path)
                except OSError:
                    continue
                if is_pad(dev):
                    p = Pad(dev, out=lambda w, d=path: words.word(w, d))
                    p.virtual = is_virtual(path, dev.name)
                    pads[path] = p
                    if not p.virtual or all(q.virtual for q in pads.values()):
                        say("pad " + dev.name.replace("\n", " "))
                        say("wake " + wake_state(path))
                    had = True
                else:
                    dev.close()
        real = any(not p.virtual for p in pads.values())
        live = {path: p for path, p in pads.items() if not (real and p.virtual)}
        fds = {p.dev.fd: path for path, p in pads.items()}
        try:
            ready, _, _ = select.select(list(fds), [], [], 0.05)
        except (OSError, ValueError):
            ready = []
        for fd in ready:
            path = fds[fd]
            try:
                for ev in pads[path].dev.read():
                    if path in live:
                        pads[path].event(ev)
            except OSError:                          # unplugged
                pads.pop(path, None)
        now = time.monotonic()
        for p in live.values():
            p.repeat(now)
        words.hold(any(p.busy() for path, p in pads.items() if path in live))
        if had and not pads:
            had = False
            words.hold(False)
            say("unpad")
        if not fds:
            time.sleep(0.2)


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, BrokenPipeError):
        os._exit(0)
