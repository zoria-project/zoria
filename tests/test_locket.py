"""LOCKET, the passwords and the keys (PRESETS D43; scripts/locket.sh, services/Locket.qml, modules/panels/LocketPanel.qml).
The user's picks: the Secret Service only (KWallet, gnome-keyring, KeePassXC serving it), a panel and the launcher's "*",
read, copy, add, change and generate; the keys (SHARDS) are read only. No cryptography of LOCKET's own.

A secret never reaches the shell's QML, a log, the IPC state or a shot: it goes through pipes, keyring → clipboard, or
the password field → keyring. The working tests here run the script against a keyring of their own: a private
dbus-daemon (its address set before anything else starts), gnome-keyring in a temporary folder, a stand-in for wl-copy,
a GNUPGHOME, an ssh-agent and a ~/.ssh of their own. Never the user's keyring, ~/.gnupg or ~/.ssh."""
import os
import re
import shutil
import signal
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/locket.sh"
read = lambda p: (ROOT / p).read_text()

NEEDED = ("dbus-daemon", "gnome-keyring-daemon", "secret-tool", "busctl")
HAVE = all(shutil.which(b) for b in NEEDED)

STANDIN = """#!/bin/sh
# stands in for wl-copy in tests: the "clipboard" is a file; it holds it until it is killed, as wl-copy --foreground does
here=$(dirname "$0")
printf '%s\\n' "$*" > "$here/clip.argv"
cat > "$here/clip"
echo holding > "$here/clip.state"
trap 'echo gone > "$here/clip.state"; exit 0' TERM INT
while :; do sleep 0.2; done
"""


class FakeKeyring:
    """A private session bus and gnome-keyring in a temporary folder, unlocked with a test password."""

    def __enter__(self):
        self.dir = Path(tempfile.mkdtemp(prefix="revish-locket-"))
        run = self.dir / "run"
        for d in ("home", "run", "gpg", "ssh", "clip"):
            (self.dir / d).mkdir(mode=0o700)
        bus = run / "bus"
        # the bus first, its address explicit: nothing below may reach the user's own session bus
        self.env = {"PATH": "/usr/bin:/bin", "HOME": str(self.dir / "home"), "LANG": "C",
                    "XDG_DATA_HOME": str(self.dir / "home/.local/share"), "XDG_CONFIG_HOME": str(self.dir / "home/.config"),
                    "XDG_CACHE_HOME": str(self.dir / "home/.cache"), "XDG_RUNTIME_DIR": str(run),
                    "DBUS_SESSION_BUS_ADDRESS": f"unix:path={bus}", "GNUPGHOME": str(self.dir / "gpg"),
                    "SSH_AUTH_SOCK": str(run / "agent.sock"), "REVISH_TEST": "1", "REVISH_SSH_DIR": str(self.dir / "ssh"),
                    "REVISH_LOCKET_CLIP": str(self.dir / "clip/locket-clip.sh")}
        standin = self.dir / "clip/locket-clip.sh"
        standin.write_text(STANDIN)
        standin.chmod(0o700)
        self.bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--nopidfile", f"--address=unix:path={bus}"],
                                    env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self._wait(lambda: bus.exists())
        self.keyring = subprocess.Popen(["gnome-keyring-daemon", "--foreground", "--unlock", "--components=secrets",
                                         f"--control-directory={run}/keyring"], env=self.env, stdin=subprocess.PIPE,
                                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.keyring.stdin.write(b"test-keyring-password")
        self.keyring.stdin.close()
        self._wait(lambda: "org.freedesktop.secrets" in self.sh("busctl", "--user", "list", "--no-pager").stdout)
        self.agent = None
        return self

    def _wait(self, cond, seconds=10):
        t0 = time.time()
        while time.time() - t0 < seconds:
            if cond():
                return
            time.sleep(0.1)
        raise RuntimeError("the fake keyring did not start")

    def sh(self, *cmd, stdin=None, timeout=30):
        return subprocess.run(list(cmd), env=self.env, input=stdin, capture_output=True, text=True, timeout=timeout)

    def locket(self, *args, stdin=None, timeout=30):
        return self.sh("sh", str(SCRIPT), *args, stdin=stdin, timeout=timeout)

    def store(self, label, secret, *attrs):
        r = self.sh("secret-tool", "store", f"--label={label}", *attrs, stdin=secret)
        assert r.returncode == 0, r.stderr

    def lookup(self, *attrs):
        return self.sh("secret-tool", "lookup", *attrs).stdout

    def clip(self):
        p = self.dir / "clip/clip"
        return p.read_text() if p.exists() else None

    def clip_state(self):
        p = self.dir / "clip/clip.state"
        return p.read_text().strip() if p.exists() else ""

    def __exit__(self, *exc):
        if self.agent:
            os.kill(self.agent, signal.SIGTERM)
        subprocess.run(["gpgconf", "--kill", "all"], env=self.env, capture_output=True)
        subprocess.run(["sh", "-c", 'p=$(cat "$XDG_RUNTIME_DIR/revish-locket-clip.pid" 2>/dev/null) && kill "$p"'], env=self.env, capture_output=True)
        for p in (self.keyring, self.bus):
            p.terminate()
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                p.kill()
        shutil.rmtree(self.dir, ignore_errors=True)


def items(out):
    import json
    rows = [json.loads(l) for l in out.splitlines() if l.strip()]
    found = {}
    for r in rows:
        if "item" in r:
            label, attrs, created, modified, locked = (p["data"] for p in r["props"])
            found[label] = {"attrs": attrs, "locked": locked, "path": r["item"]}
    return rows, found


@unittest.skipUnless(HAVE, "needs " + ", ".join(NEEDED))
class WithAKeyringOfItsOwn(unittest.TestCase):
    def test_the_list_is_metadata_only(self):
        with FakeKeyring() as k:
            k.store("mail / personal", "s3cret-mail-1", "service", "mail", "username", "re.v")
            k.store("router-admin", "s3cret-router-2", "service", "router", "user", "admin")
            r = k.locket("items")
            rows, found = items(r.stdout)
            self.assertEqual(rows[0], {"service": True})
            self.assertEqual(set(found), {"mail / personal", "router-admin"})
            self.assertEqual(found["mail / personal"]["attrs"]["username"], "re.v")
            self.assertTrue(any(r.get("collection", "").endswith("/login") for r in rows))
            self.assertNotIn("s3cret", r.stdout + r.stderr)

    def test_no_service_says_so(self):
        env = {"PATH": "/usr/bin:/bin", "HOME": tempfile.mkdtemp(), "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent/bus",
               "XDG_RUNTIME_DIR": tempfile.mkdtemp()}
        r = subprocess.run(["sh", str(SCRIPT), "items"], env=env, capture_output=True, text=True, timeout=20)
        self.assertEqual(r.stdout.strip(), '{"service":false}')

    def test_copy_goes_through_a_pipe_and_is_gone_after_its_time(self):
        with FakeKeyring() as k:
            k.store("mail / personal", "s3cret-mail-1", "service", "mail", "username", "re.v")
            t0 = time.time()
            r = k.locket("copy", "2", "service", "mail", "username", "re.v")
            self.assertEqual(r.stdout.split(), ["copied", "2", "cleared"])
            self.assertGreaterEqual(time.time() - t0, 1.5)
            self.assertEqual(k.clip(), "s3cret-mail-1")                          # the clipboard got it, on stdin
            self.assertNotIn("s3cret", (k.dir / "clip/clip.argv").read_text())   # never as an argument
            self.assertNotIn("s3cret", r.stdout + r.stderr)
            time.sleep(0.5)
            self.assertEqual(k.clip_state(), "gone")                              # and the holder let go of it

    def test_clear_now(self):
        with FakeKeyring() as k:
            k.store("nas", "s3cret-nas-3", "service", "nas")
            p = subprocess.Popen(["sh", str(SCRIPT), "copy", "60", "service", "nas"], env=k.env, stdout=subprocess.PIPE, text=True)
            self.assertEqual(p.stdout.readline().strip(), "copied 60")
            time.sleep(0.5)
            self.assertEqual(k.clip_state(), "holding")
            self.assertEqual(k.locket("clear").stdout.strip(), "cleared")
            time.sleep(0.6)
            self.assertEqual(k.clip_state(), "gone")
            p.wait(5)
            p.stdout.close()

    def test_nothing_found_copies_nothing(self):
        with FakeKeyring() as k:
            r = k.locket("copy", "5", "service", "nothing-like-this")
            self.assertEqual(r.stdout.strip(), "failed lookup")
            self.assertIsNone(k.clip())

    def test_store_from_stdin_and_change_in_place(self):
        with FakeKeyring() as k:
            attrs = ("application", "revish-locket", "title", "forge", "username", "dev")
            self.assertEqual(k.locket("store", "forge", "", *attrs, stdin="first-pass-4").stdout.strip(), "stored")
            self.assertEqual(k.lookup(*attrs), "first-pass-4")
            _, found = items(k.locket("items").stdout)
            a = found["forge"]["attrs"]
            pairs = [x for kv in sorted(a.items()) for x in kv]                    # as the panel sends them back
            self.assertEqual(k.locket("store", "forge", "", *pairs, stdin="second-pass-5").stdout.strip(), "stored")
            _, found = items(k.locket("items").stdout)
            self.assertEqual(list(found), ["forge"])                                # changed, not added
            self.assertEqual(k.lookup(*attrs), "second-pass-5")

    def test_generate(self):
        with FakeKeyring() as k:
            attrs = ("application", "revish-locket", "title", "shop", "username", "me")
            r = k.locket("generate", "32", "symbols", "1", "shop", "", *attrs)
            self.assertEqual(r.stdout.split(), ["stored", "copied", "1", "cleared"])
            pw = k.lookup(*attrs)
            self.assertEqual(len(pw), 32)
            self.assertRegex(pw, r"^[A-Za-z0-9!#%+=?@_.,:-]{32}$")
            self.assertEqual(k.clip(), pw)
            self.assertNotIn(pw, r.stdout + r.stderr)
            r = k.locket("generate", "20", "letters", "1", "shop2", "", "title", "shop2")
            self.assertRegex(k.lookup("title", "shop2"), r"^[A-Za-z0-9]{20}$")

    def test_lock(self):
        with FakeKeyring() as k:
            k.store("mail", "s3cret-6", "service", "mail")
            self.assertEqual(k.locket("lock", "/org/freedesktop/secrets/collection/login").stdout.strip(), "locked")
            _, found = items(k.locket("items").stdout)
            self.assertTrue(found["mail"]["locked"])

    @unittest.skipUnless(shutil.which("ssh-agent") and shutil.which("gpg"), "needs ssh-agent and gpg")
    def test_shards_are_public_data(self):
        with FakeKeyring() as k:
            ssh = k.dir / "ssh"
            k.sh("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "laptop", "-f", str(ssh / "id_ed25519"))
            k.sh("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "old", "-f", str(ssh / "id_old"))
            (ssh / "id_old").unlink()                                               # a public key alone
            a = k.sh("ssh-agent", "-s", "-a", k.env["SSH_AUTH_SOCK"]).stdout
            k.agent = int(re.search(r"SSH_AGENT_PID=(\d+)", a).group(1))
            k.sh("ssh-add", "-q", str(ssh / "id_ed25519"))
            k.sh("gpg", "--batch", "--pinentry-mode", "loopback", "--passphrase", "", "--quick-gen-key",
                 "Test Person <test@example.invalid>", "ed25519", "sign", "2y", timeout=60)
            out = k.locket("shards", timeout=60).stdout
            self.assertIn("#agent", out)
            self.assertRegex(out, r"256 SHA256:\S+ laptop \(ED25519\)")
            self.assertIn("#pub\tid_ed25519\tprivate", out)
            self.assertIn("#pub\tid_old\tpublic", out)
            self.assertRegex(out, r"(?m)^pub:[-u]:255:22:")                         # validity unknown: no trustdb check here
            self.assertRegex(out, r"(?m)^sec:")
            self.assertNotIn("PRIVATE KEY", out)
            self.assertTrue(out.rstrip().endswith("#end"))


class ClipKeeper(unittest.TestCase):
    def test_a_sensitive_copy_is_not_kept(self):
        # wl-paste --watch runs clip-keeper.sh with CLIPBOARD_STATE=sensitive for wl-copy --sensitive: cliphist never sees it
        d = Path(tempfile.mkdtemp())
        (d / "cliphist").write_text('#!/bin/sh\necho "$@" >> "$(dirname "$0")/called"\ncat > /dev/null\n')
        (d / "cliphist").chmod(0o700)
        env = {"PATH": f"{d}:/usr/bin:/bin", "CLIPBOARD_STATE": "sensitive"}
        subprocess.run(["sh", str(ROOT / "scripts/clip-keeper.sh")], env=env, input="s3cret-7", text=True, timeout=10)
        self.assertFalse((d / "called").exists())
        env["CLIPBOARD_STATE"] = "data"                                             # an ordinary copy is kept
        subprocess.run(["sh", str(ROOT / "scripts/clip-keeper.sh")], env=env, input="hello", text=True, timeout=10)
        self.assertIn("store", (d / "called").read_text())
        shutil.rmtree(d)


class TheScript(unittest.TestCase):
    def test_a_secret_has_no_way_out(self):
        s = read("scripts/locket.sh")
        self.assertNotIn("secret-tool search", s)                                   # it prints secrets
        self.assertIn("wl-copy --sensitive --foreground", s)
        self.assertNotRegex(s, r"echo \"?\$pw")
        self.assertNotRegex(s, r"say \"?\$pw")
        for line in s.splitlines():                                                 # $pw only ever into a pipe or emptied
            if "$pw" in line and not line.lstrip().startswith("#"):
                self.assertRegex(line, r"printf '%s' \"\$pw\" \||\[ \"\$\{#pw\}\"|pw=\"\"|\[ -n \"\$pw\" \]", line)
        self.assertIn("/dev/urandom", s)
        self.assertIn('[ "${REVISH_TEST:-}" = 1 ] && [ -n "${REVISH_LOCKET_CLIP:-}" ]', s)   # the stand-in only in tests


class TheShell(unittest.TestCase):
    def test_no_secret_in_the_qml(self):
        svc = read("services/Locket.qml")
        for never in ('"secret-tool"', "console.log"):                             # the script does that, through pipes
            self.assertNotIn(never, svc)
        for line in svc.splitlines():                                                   # wl-copy only for a login (no secret)
            if '"wl-copy"' in line:
                self.assertIn("function copyUser(item)", line)
        self.assertIn('onStarted: { write(root.typed); root.typed = ""; stdinEnabled = false }', svc)   # typed: on stdin, then forgotten
        panel = read("modules/panels/LocketPanel.qml")
        self.assertEqual(panel.count("echoMode: TextInput.Password"), 2)               # both password fields: hidden and silent
        self.assertNotIn("console.log", panel)
        self.assertIn('"•  •  •  •  •  •  •  •"', panel)                                 # a password is never shown

    def test_the_ipc_state_says_little(self):
        shell = read("shell.qml")
        block = shell.split('target: "locket"')[1].split("function refresh()")[0]
        self.assertNotIn("attrs:", block)                                               # no attribute dump
        self.assertNotIn("secret:", block.split("gpg:")[0])                            # (gpg's "secret" is where the key is)
        self.assertIn("login: i.user", block)

    def test_wiring(self):
        shell = read("shell.qml")
        self.assertIn('PanelLoader { wanted: Panels.isOpen("locket"); LocketPanel {} }', shell)
        self.assertIn('key: "locket"', read("services/Panels.qml"))
        settings, config = read("services/Settings.qml"), read("config/Config.qml")
        for key in ("locketClearSecs", "locketLength", "locketSymbols", "locketWarnDays"):
            self.assertRegex(settings, rf'group: "LOCKET", target: "config", key: "{key}".*noPreset: true')
            self.assertRegex(config, rf"property (int|bool) {key}:")
        self.assertIn('"LOCKET"', read("modules/settings/settingsPages.js"))
        self.assertIn("LOCKET", read("modules/settings/aeroPages.js"))
        launcher = read("modules/launcher/Launcher.qml")
        for part in ('query.startsWith("*")', 'r.kind === "locket") Locket.copy(r.item)', "Locket.copyUser(r.item)"):
            self.assertIn(part, launcher)


if __name__ == "__main__":
    unittest.main()
