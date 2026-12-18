"""Waking the computer from a gamepad (ROADMAP 187): the udev rule install.sh installs for CART first
(integrations/udev/70-zoria-pad-wake.rules) and zoria-cart pad's report of the pad's port (wake enabled|disabled|blocked|unknown).

Nothing here touches the real /sys or /etc: the rule's RUN is run against a made-up sysfs tree (its /sys replaced by
a folder of this test's), and zoria-cart pad reads the same kind of tree through its sysfs argument.

    python3 tests/test_pad_wake.py --session    (tests/run.py stage "pad-wake")

The session part: a private Wayfire session (tests/wsession.py) with zoria-cart pad's pretend pad, without the rule. While
the pad's port says nothing ("wake unknown", as the pretend pad starts) there is no WAKE tile on CART's settings; once
it says "wake disabled" the tile is there and A on it says the installer's option and the exact commands."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RULES = ROOT / "integrations/udev/70-zoria-pad-wake.rules"
CART = ROOT / "bin/zoria-cart"


def rule_lines():
    return [ln for ln in RULES.read_text().splitlines() if ln.strip() and not ln.lstrip().startswith("#")]


def pairs(line):
    """One rule line -> [(key, operator, value)], the way udev reads it: KEY op "value", separated by commas."""
    out, rest = [], line.strip()
    while rest:
        m = re.match(r'([A-Z_]+(?:\{[^}]*\})?)\s*(==|!=|\+=|-=|:=|=)\s*"((?:[^"\\]|\\.)*)"\s*(?:,\s*|$)', rest)
        if not m:
            raise ValueError(f"cannot read the rule at: {rest[:60]}")
        out.append(m.groups())
        rest = rest[m.end():]
    return out


def unescape(value):
    """udev's own substitutions in a RUN value: $$ is $, %% is %."""
    return value.replace("$$", "\0").replace("%%", "%").replace("\0", "$")


class Rules(unittest.TestCase):
    def test_udevadm_verify_accepts_it(self):
        if not shutil.which("udevadm") or subprocess.run(["udevadm", "verify", "--help"], capture_output=True).returncode != 0:
            self.skipTest("udevadm verify needs systemd 254 or newer")
        r = subprocess.run(["udevadm", "verify", str(RULES)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_it_parses_and_matches_only_usb_gamepads(self):
        lines = rule_lines()
        self.assertEqual(len(lines), 1)
        p = pairs(lines[0])
        match = {(k, op): v for k, op, v in p if op in ("==", "!=")}
        self.assertEqual(match[("SUBSYSTEM", "==")], "input")
        self.assertEqual(match[("SUBSYSTEMS", "==")], "usb")                 # Bluetooth and Steam's virtual pad: not here
        self.assertEqual(match[("ENV{ID_BUS}", "==")], "usb")                # a Bluetooth pad behind a USB adapter: not here
        self.assertEqual(match[("ENV{ID_INPUT_JOYSTICK}", "==")], "1")       # gamepads only
        self.assertEqual(match[("ENV{ID_INPUT_KEYBOARD}", "!=")], "1")       # never a keyboard
        self.assertEqual(match[("ENV{ID_INPUT_MOUSE}", "!=")], "1")          # never a mouse
        self.assertIn("add", match[("ACTION", "==")].split("|"))
        # no blanket assignment on every USB device
        self.assertFalse([k for k, op, _ in p if k.startswith("ATTR") and op == "="])
        self.assertNotIn('SUBSYSTEM=="usb"', RULES.read_text().split("\nACTION", 1)[1])

    def run_rule(self, sysfs, devpath):
        run = next(v for k, op, v in pairs(rule_lines()[0]) if k == "RUN")
        words = unescape(run)
        self.assertTrue(words.startswith("/bin/sh -c '") and words.endswith("'"))
        script = words[len("/bin/sh -c '"):-1].replace("/sys", str(sysfs))
        r = subprocess.run(["sh", "-c", script], env={"DEVPATH": devpath, "PATH": os.environ["PATH"]}, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_its_run_switches_on_the_pad_and_nothing_else(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Tree(Path(tmp))
            ctl = t.controller("pci0000:00/0000:00:14.0", "disabled")
            pad_dev = t.usb(ctl / "usb1/1-2", "disabled")
            mouse = t.usb(ctl / "usb1/1-3", "disabled")
            hub = ctl / "usb1"
            (hub / "power").mkdir(parents=True, exist_ok=True)
            (hub / "power/wakeup").write_text("enabled\n")
            node = pad_dev / "1-2:1.0/input/input7"
            node.mkdir(parents=True)
            self.run_rule(t.root, "/" + str(node.relative_to(t.root)))
            self.assertEqual((pad_dev / "power/wakeup").read_text().strip(), "enabled")
            self.assertEqual((mouse / "power/wakeup").read_text().strip(), "disabled")     # the mouse beside it stays
            self.assertEqual((ctl / "power/wakeup").read_text().strip(), "enabled")        # the controller: it was needed
            # a controller that may wake already is left as it is (nothing written)
            ctl2 = t.controller("pci0000:00/0000:00:15.0", "enabled")
            pad2 = t.usb(ctl2 / "usb2/2-1", "disabled")
            (pad2 / "2-1:1.0/input/input9").mkdir(parents=True)
            before = (ctl2 / "power/wakeup").stat().st_mtime_ns
            self.run_rule(t.root, "/" + str((pad2 / "2-1:1.0/input/input9").relative_to(t.root)))
            self.assertEqual((pad2 / "power/wakeup").read_text().strip(), "enabled")
            self.assertEqual((ctl2 / "power/wakeup").stat().st_mtime_ns, before)
            # a Bluetooth pad behind a USB adapter: the adapter is left alone
            adapter = t.usb(ctl / "usb1/1-9", "disabled")
            bt = adapter / "1-9:1.0/bluetooth/hci0/hci0:256/0005:054C:0CE6.0002/input/input10"
            bt.mkdir(parents=True)
            self.run_rule(t.root, "/" + str(bt.relative_to(t.root)))
            self.assertEqual((adapter / "power/wakeup").read_text().strip(), "disabled")


class Tree:
    """A made-up /sys: devices under ROOT/devices, /dev/input/eventN as ROOT/class/input/eventN/device links."""

    def __init__(self, root):
        self.root = root
        (root / "devices").mkdir(parents=True, exist_ok=True)
        (root / "class/input").mkdir(parents=True, exist_ok=True)

    def controller(self, rel, wakeup):
        d = self.root / "devices" / rel
        (d / "power").mkdir(parents=True, exist_ok=True)
        (d / "class").write_text("0x0c0330\n")
        (d / "power/wakeup").write_text(wakeup + "\n")
        return d

    def usb(self, d, wakeup):
        (d / "power").mkdir(parents=True, exist_ok=True)
        (d / "idVendor").write_text("045e\n")
        if wakeup is not None:
            (d / "power/wakeup").write_text(wakeup + "\n")
        return d

    def event(self, name, device):
        device.mkdir(parents=True, exist_ok=True)
        link = self.root / "class/input" / name
        link.mkdir()
        (link / "device").symlink_to(device)
        return f"/dev/input/{name}"


class PadWake(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.t = Tree(Path(self.tmp.name))

    def tearDown(self):
        self.tmp.cleanup()

    def state(self, path):
        out = subprocess.run([str(CART), "pad-test"], input=f"wake {path} {self.t.root}\n", capture_output=True, text=True).stdout.strip()
        return out.removeprefix("wake ")

    def test_enabled_disabled_blocked(self):
        ctl = self.t.controller("pci0000:00/0000:00:14.0", "enabled")
        on = self.t.usb(ctl / "usb1/1-2", "enabled")
        off = self.t.usb(ctl / "usb1/1-3", "disabled")
        self.assertEqual(self.state(self.t.event("event5", on / "1-2:1.0/input/input5")), "enabled")
        self.assertEqual(self.state(self.t.event("event6", off / "1-3:1.0/0003:045E:028E.0001/input/input6")), "disabled")
        shut = self.t.controller("pci0000:00/0000:00:15.0", "disabled")
        held = self.t.usb(shut / "usb2/2-1", "enabled")
        self.assertEqual(self.state(self.t.event("event7", held / "2-1:1.0/input/input7")), "blocked")

    def test_unknown_where_there_is_no_usb_device(self):
        virt = self.t.root / "devices/virtual/input/input9"
        self.assertEqual(self.state(self.t.event("event9", virt)), "unknown")                   # Steam's virtual pad
        adapter = self.t.usb(self.t.controller("pci0000:00/0000:00:14.0", "enabled") / "usb1/1-9", "enabled")
        bt = adapter / "1-9:1.0/bluetooth/hci0/hci0:256/0005:054C:0CE6.0002/input/input10"
        self.assertEqual(self.state(self.t.event("event10", bt)), "unknown")                    # a Bluetooth pad: not its adapter's state
        self.assertEqual(self.state("/dev/input/event99"), "unknown")                           # gone
        no_file = self.t.usb(self.t.root / "devices/pci0000:00/0000:00:16.0/usb3/3-1", None)
        self.assertEqual(self.state(self.t.event("event11", no_file / "3-1:1.0/input/input11")), "unknown")

    def test_the_word_reaches_the_shell_as_before(self):
        text = (ROOT / "services/Cart.qml").read_text()
        self.assertIn('else if (w.indexOf("wake ") === 0) padWake = w.slice(5)', text)
        screen = (ROOT / "modules/cart/CartScreen.qml").read_text()
        self.assertIn('Cart.padWake === "disabled" || Cart.padWake === "blocked"', screen)     # the WAKE tile, then only
        self.assertIn('integrations/udev/70-zoria-pad-wake.rules', screen)                      # it says how
        self.assertIn("install.sh --pad-wake", screen)


def session_main():
    import json
    import time
    sys.path.insert(0, str(ROOT / "tests"))
    from wsession import session
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    shots = ROOT / ".work/shots"
    shots.mkdir(parents=True, exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix="zoria-pad-wake-"))
    for d in ("Steam", "Pictures", "Videos", "Music"):
        (base / d).mkdir()
    words = base / "pad-words"
    words.write_text("")
    extra = {"ZORIA_CART_STEAM": str(base / "Steam"), "ZORIA_CART_PICTURES": str(base / "Pictures"), "ZORIA_CART_VIDEOS": str(base / "Videos"),
             "ZORIA_CART_MUSIC": str(base / "Music"), "ZORIA_CART_PAD_STUB": str(words), "ZORIA_CART_DRYRUN": "1"}
    with session("STANDARD", env_extra=extra) as env:
        def qs(*args):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *args], env=env, capture_output=True, text=True).stdout.strip()

        def state():
            try:
                return json.loads(qs("cart", "state") or "{}")
            except ValueError:
                return {}

        def wait(cond, t=10.0):
            t0 = time.time()
            while time.time() - t0 < t:
                st = state()
                if st and cond(st):
                    return st
                time.sleep(0.3)
            return state()

        def press(*w):
            with open(words, "a") as f:
                f.write("\n".join(w) + "\n")
            time.sleep(0.6)

        for _ in range(60):
            if qs("action", "inspect").startswith("{"):
                break
            time.sleep(0.5)
        qs("cart", "open")
        st = wait(lambda st: st.get("active") and st.get("pad") == "Stub Pad", 15)
        check(st.get("active") is True and st.get("padWake") == "unknown", f"CART is open with the pretend pad, wake unknown ({st.get('padWake')!r})")
        qs("cart", "pivot", "settings")
        time.sleep(1.0)
        qs("cart", "focus", "set:wake")
        qs("cart", "key", "accept")
        time.sleep(0.8)
        check(state().get("hint", "") == "", "no WAKE tile while the port's state is unknown (a test session, no rule needed)")
        press("wake disabled")
        st = wait(lambda st: st.get("padWake") == "disabled", 6)
        check(st.get("padWake") == "disabled", "the pad says its port may not wake the machine")
        time.sleep(0.8)
        qs("cart", "focus", "set:wake")
        qs("cart", "key", "accept")
        st = wait(lambda st: st.get("hint", "") != "", 4)
        hint = st.get("hint", "")
        check("./install.sh --pad-wake" in hint and str(ROOT / "integrations/udev/70-zoria-pad-wake.rules") in hint
              and "/etc/udev/rules.d/70-zoria-pad-wake.rules" in hint and "udevadm control --reload" in hint,
              f"A on the WAKE tile says how to allow it ({hint[:90]!r}...)")
        subprocess.run(["grim", str(shots / "pad-wake-tile.png")], env=env)
        press("wake blocked")
        st = wait(lambda st: st.get("padWake") == "blocked", 6)
        qs("cart", "focus", "set:wake")
        qs("cart", "key", "accept")
        time.sleep(0.8)
        check("Wake on USB" in state().get("hint", ""), "blocked: the firmware's Wake on USB is named too")
        press("wake enabled")
        wait(lambda st: st.get("padWake") == "enabled", 6)
        qs("cart", "close")
        try:
            log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
        except (OSError, KeyError):
            log = ""
        import re
        bad = [ln for ln in re.sub(r"\x1b\[[0-9;]*m", "", log).splitlines()
               if re.search(r"\b(WARN|ERROR)\b", ln) and re.search(r"modules/cart|Cart\.qml|CartScreen|CartTile", ln)]
        check(not bad, f"no warnings from CART {bad[:3]}")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--session"]:
        sys.exit(session_main())
    unittest.main()
