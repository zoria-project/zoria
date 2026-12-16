#!/usr/bin/env python3
"""CART's gamepad: reads every game controller under /dev/input (python-evdev) and prints one word a press, which the
shell turns into the same moves as the keys (services/Cart.qml). It runs only while CART is open and only reads.

    up down left right      the D-pad, or the left stick pushed past half way (repeats while held)
    accept back             the bottom and the right face buttons (A / B on most pads, cross / circle on others)
    x y                     the left and the top face buttons
    prev next               the shoulder buttons: the pivot before and after
    menu leave              start / select (menu), the guide button (leave: back to the desktop)

Controllers plugged in later are picked up within two seconds. Without python-evdev, or with no permission to read
/dev/input (the "input" group), it prints "nopad" once and ends: the keys still work.
"""
import os
import select
import sys
import time

try:
    import evdev
    from evdev import ecodes as e
except ImportError:
    print("nopad", flush=True)
    sys.exit(0)

BUTTONS = {
    e.BTN_SOUTH: "accept", e.BTN_EAST: "back", e.BTN_WEST: "x", e.BTN_NORTH: "y",
    e.BTN_TL: "prev", e.BTN_TR: "next", e.BTN_START: "menu", e.BTN_SELECT: "menu", e.BTN_MODE: "leave",
    e.BTN_DPAD_UP: "up", e.BTN_DPAD_DOWN: "down", e.BTN_DPAD_LEFT: "left", e.BTN_DPAD_RIGHT: "right",
}
REPEAT_FIRST, REPEAT_NEXT = 0.42, 0.14


def say(word):
    print(word, flush=True)


def is_pad(dev):
    caps = dev.capabilities()
    keys = caps.get(e.EV_KEY, [])
    return e.BTN_SOUTH in keys or e.BTN_GAMEPAD in keys


class Pad:
    def __init__(self, dev):
        self.dev = dev
        self.ranges = {}
        for code, info in dev.capabilities(absinfo=True).get(e.EV_ABS, []):
            self.ranges[code] = (info.min, info.max)
        self.held = {}          # direction -> next repeat time

    def norm(self, code, value):
        lo, hi = self.ranges.get(code, (-1, 1))
        if hi == lo:
            return 0.0
        return (2.0 * (value - lo) / (hi - lo)) - 1.0

    def direction(self, name, on):
        if on and name not in self.held:
            say(name)
            self.held[name] = time.monotonic() + REPEAT_FIRST
        elif not on:
            self.held.pop(name, None)

    def event(self, ev):
        if ev.type == e.EV_KEY and ev.code in BUTTONS:
            word = BUTTONS[ev.code]
            if word in ("up", "down", "left", "right"):
                self.direction(word, ev.value != 0)
            elif ev.value == 1:
                say(word)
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
                say(name)
                self.held[name] = now + REPEAT_NEXT


def main():
    pads, last_scan = {}, 0.0
    while True:
        now = time.monotonic()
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
                    pads[path] = Pad(dev)
                    say("pad " + dev.name.replace("\n", " "))
                else:
                    dev.close()
        fds = {p.dev.fd: path for path, p in pads.items()}
        try:
            ready, _, _ = select.select(list(fds), [], [], 0.05)
        except (OSError, ValueError):
            ready = []
        for fd in ready:
            path = fds[fd]
            try:
                for ev in pads[path].dev.read():
                    pads[path].event(ev)
            except OSError:                          # unplugged
                pads.pop(path, None)
        now = time.monotonic()
        for p in pads.values():
            p.repeat(now)
        if not fds:
            time.sleep(0.2)


if __name__ == "__main__":
    try:
        main()
    except (KeyboardInterrupt, BrokenPipeError):
        os._exit(0)
