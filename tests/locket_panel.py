#!/usr/bin/env python3
"""LOCKET, the passwords and the keys (PRESETS D43; services/Locket.qml, scripts/locket.sh; the window is a program of its own, bin/zoria-locket)
in a private labwc session (tests/lsession.py), against a keyring of the test's own: gnome-keyring on the session's
private bus (it activates nothing, so nothing of the user's can answer), its files in a temporary folder, unlocked with a
test password; an ssh-agent, a ~/.ssh and a GNUPGHOME of its own. Never the user's keyring, ~/.gnupg or ~/.ssh.

The entries show; COPY puts a password on the clipboard marked sensitive (what wl-paste --watch reports to a clipboard
history) and takes it off again after config.locketClearSecs; GENERATE saves a new one; no secret ever appears in the
IPC state; SHARDS shows the keys and marks the subkey that ends in ten days. Shots go to .work/shots.

    python3 tests/locket_panel.py
"""
import json
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"
SECRETS = {"mail / personal": "fake-mail-secret-81", "router-admin": "fake-router-secret-82", "forge": "fake-forge-secret-83"}


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="zoria-locket-sess-"))
    for d in ("data", "gpg", "ssh", "agent"):
        (tmp / d).mkdir(mode=0o700)
    own = {"GNUPGHOME": str(tmp / "gpg"), "SSH_AUTH_SOCK": str(tmp / "agent/agent.sock"), "ZORIA_SSH_DIR": str(tmp / "ssh"), "LOCKET_SSH": str(tmp / "ssh")}
    keyring = agent = watch = None
    seen = []                                       # every state the IPC gave: no secret may be in any of them
    try:
        with session("VESPER", extra={"config.locketClearSecs": 4}, env_extra=own) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "locket", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def state():
                s = call("state")
                seen.append(s)
                try:
                    return json.loads(s or "{}")
                except ValueError:
                    return {}

            def wait(cond, seconds=20):
                t0 = time.time()
                while time.time() - t0 < seconds:
                    s = state()
                    if cond(s):
                        return s
                    time.sleep(0.4)
                return state()

            def paste():
                return subprocess.run(["wl-paste", "-n"], env=env, capture_output=True, text=True, timeout=10).stdout

            # the keyring: on this session's bus (its address is in env), its files in tmp, nothing activated
            kenv = {**env, "XDG_DATA_HOME": str(tmp / "data")}
            keyring = subprocess.Popen(["gnome-keyring-daemon", "--foreground", "--unlock", "--components=secrets",
                                        f"--control-directory={env['XDG_RUNTIME_DIR']}/keyring"], env=kenv, stdin=subprocess.PIPE,
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            keyring.stdin.write(b"test-keyring-password")
            keyring.stdin.close()
            t0 = time.time()
            while time.time() - t0 < 10 and "org.freedesktop.secrets" not in subprocess.run(["busctl", "--user", "list", "--no-pager"], env=env, capture_output=True, text=True).stdout:
                time.sleep(0.2)
            for label, attrs in (("mail / personal", ["service", "mail", "username", "re.v", "url", "https://mail.example.org"]),
                                 ("router-admin", ["service", "router", "user", "admin"]),
                                 ("forge", ["application", "zoria-locket", "title", "forge", "username", "dev"])):
                subprocess.run(["secret-tool", "store", f"--label={label}", *attrs], env=kenv, input=SECRETS[label], text=True, check=True)

            # the keys: two SSH keys (one in the agent), one GPG key whose encryption subkey ends in ten days
            ssh = tmp / "ssh"
            subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "laptop", "-f", str(ssh / "id_ed25519")], check=True)
            subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "server", "-f", str(ssh / "id_server")], check=True)
            a = subprocess.run(["ssh-agent", "-s", "-a", own["SSH_AUTH_SOCK"]], capture_output=True, text=True).stdout
            agent = int(re.search(r"SSH_AGENT_PID=(\d+)", a).group(1))
            subprocess.run(["ssh-add", "-q", str(ssh / "id_ed25519")], env={**env, **own}, check=True)
            genv = {**env, **own}
            subprocess.run(["gpg", "--batch", "--pinentry-mode", "loopback", "--passphrase", "", "--quick-gen-key",
                            "Test Person <test@example.invalid>", "ed25519", "sign", "2y"], env=genv, capture_output=True, check=True, timeout=60)
            fp = re.search(r"^fpr:+([0-9A-F]{40}):", subprocess.run(["gpg", "--batch", "--with-colons", "--list-keys"], env=genv, capture_output=True, text=True).stdout, re.M).group(1)
            subprocess.run(["gpg", "--batch", "--pinentry-mode", "loopback", "--passphrase", "", "--quick-add-key", fp, "cv25519", "encr", "10d"],
                           env=genv, capture_output=True, check=True, timeout=60)

            # what a clipboard history would be told about each copy
            rec = tmp / "clipboard-states"
            watch = subprocess.Popen(["wl-paste", "--watch", "sh", "-c", f'echo "${{CLIPBOARD_STATE:-}}" >> {rec}; cat > /dev/null'], env=env,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            subprocess.run(["wl-copy", "something ordinary"], env=env)
            time.sleep(1)

            def there():
                return "io.github.zoria_project.locket" in subprocess.run(["busctl", "--user", "list", "--no-pager"], env=env, capture_output=True, text=True).stdout

            check(not there(), "LOCKET's program is not started with the shell")
            call("open")
            t0 = time.time()
            while time.time() - t0 < 15 and not there():
                time.sleep(0.2)
            check(there(), "the LOCKET panel opens the program")
            call("refresh")
            s = wait(lambda s: s.get("service") and len(s.get("entries", [])) == 3)
            check(s.get("service") is True and sorted(e["label"] for e in s.get("entries", [])) == sorted(SECRETS),
                  f"the entries of the keyring show ({[e['label'] for e in s.get('entries', [])]})")
            mail = next((e for e in s.get("entries", []) if e["label"] == "mail / personal"), {})
            check(mail.get("login") == "re.v" and mail.get("service") == "mail" and set(mail) == {"label", "service", "login", "locked"},
                  f"the state names an entry by its label, service and login only ({mail})")
            time.sleep(1)
            subprocess.run(["grim", str(SHOTS / "locket-passwords.png")], env=env)

            check(call("copy", "mail / personal") == "true", "COPY")
            s = wait(lambda s: s.get("holding"), 15)
            check(s.get("holding") and s.get("held") == "mail / personal", "the password is held on the clipboard")
            got = paste()
            check(got == SECRETS["mail / personal"], f"and it is what a paste gives ({len(got)} characters{', the ordinary copy' if got == 'something ordinary' else ''})")
            time.sleep(0.6)
            states = rec.read_text().split() if rec.exists() else []
            check(states[-1:] == ["sensitive"], f"marked sensitive, so no clipboard history keeps it ({states})")
            if shutil.which("cliphist"):                       # the shell's own keeper (scripts/clip-keeper.sh), its history the session's
                kept = subprocess.run(["cliphist", "list"], env=env, capture_output=True, text=True, timeout=10).stdout
                check("something ordinary" in kept and SECRETS["mail / personal"] not in kept,
                      f"the shell's clipboard history kept the ordinary copy and not the password ({len(kept.splitlines())} entries)")
            subprocess.run(["grim", str(SHOTS / "locket-copied.png")], env=env)
            s = wait(lambda s: not s.get("holding"), 10)
            check(not s.get("holding") and paste() != SECRETS["mail / personal"], "after config.locketClearSecs it is gone")

            call("generateFor", "shop", "me", "https://shop.example")
            s = wait(lambda s: any(e["label"] == "shop" for e in s.get("entries", [])) and s.get("holding"), 20)
            made = subprocess.run(["secret-tool", "lookup", "application", "zoria-locket", "title", "shop"], env=kenv, capture_output=True, text=True).stdout
            check(len(made) == 24 and paste() == made, f"GENERATE: 24 characters saved, and on the clipboard ({len(made)})")
            SECRETS["shop"] = made
            call("clear")
            s = wait(lambda s: not s.get("holding"), 10)
            check(not s.get("holding") and paste() != made, "CLEAR NOW takes it off")

            call("page", "shards")
            call("refreshShards")
            s = wait(lambda s: len(s.get("ssh", [])) == 2 and len(s.get("gpg", [])) == 1, 30)
            byname = {k["name"]: k for k in s.get("ssh", [])}
            check(byname.get("id_ed25519", {}).get("inAgent") is True and byname.get("id_server", {}).get("inAgent") is False,
                  f"SHARDS: the SSH keys, the one in the agent marked ({sorted(byname)})")
            exp = s.get("expiring", [])
            check(len(exp) == 1 and exp[0]["part"] == "encrypt subkey" and 8 <= exp[0]["days"] <= 10,
                  f"the GPG subkey that ends in ten days is marked ({exp})")
            time.sleep(1)
            subprocess.run(["grim", str(SHOTS / "locket-shards.png")], env=env)

            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "panel", "close", "locket"], env=env, capture_output=True, timeout=30)
            t0 = time.time()
            while time.time() - t0 < 10 and there():
                time.sleep(0.2)
            check(not there(), "closing the panel closes it, and nothing is left running")

            leaked = [name for name, v in SECRETS.items() if any(v in x for x in seen)]
            check(not leaked, f"no secret in any IPC state ({len(seen)} read; leaked: {leaked})")
            log = Path(env["ZORIA_WORK"]) / "qs2.log"
            text = log.read_text(errors="replace") if log.exists() else ""
            check(not any(v in text for v in SECRETS.values()), "nor in the shell's log")
    finally:
        for p in (watch, keyring):
            if p:
                p.terminate()
        if agent:
            subprocess.run(["kill", str(agent)])
        subprocess.run(["gpgconf", "--kill", "all"], env={"GNUPGHOME": own["GNUPGHOME"], "PATH": "/usr/bin:/bin"}, capture_output=True)
        shutil.rmtree(tmp, ignore_errors=True)
    print("locket: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(1))
    sys.exit(main())
