"""LOCKET's files from the shell (ROADMAP 21; services/Locket.qml, scripts/locket-files.sh) in a private labwc session,
on a GNUPGHOME of the test's own (never ~/.gnupg): what a right click offers for each kind of file, the key made on your
say-so in SHARDS, lock and unlock, sign and check, and Lock for… with someone's imported key.

    python3 tests/locket_files_panel.py
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="rlf-"))
    home, theirs = tmp / "gpg", tmp / "theirs"
    for h in (home, theirs):
        h.mkdir(mode=0o700)
    their_env = dict(os.environ, GNUPGHOME=str(theirs))
    subprocess.run(["gpg", "--batch", "--quiet", "--pinentry-mode", "loopback", "--passphrase", "", "--quick-generate-key", "Someone Else <else@example.org>",
                    "default", "default", "never"], env=their_env, check=True, capture_output=True)
    (tmp / "else.asc").write_text(subprocess.run(["gpg", "--batch", "--armor", "--export", "else@example.org"], env=their_env, check=True, capture_output=True, text=True).stdout)
    paper = tmp / "paper.txt"
    paper.write_text("the original\n")
    try:
        with session("STANDARD", env_extra={"GNUPGHOME": str(home)}) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def fs():
                try:
                    return json.loads(call("locket", "fileState") or "{}")
                except ValueError:
                    return {}

            def wait(cond, seconds=25):
                t0 = time.time()
                while time.time() - t0 < seconds:
                    if cond():
                        return True
                    time.sleep(0.3)
                return cond()

            def menu(p):
                return json.loads(call("locket", "fileMenu", str(p)) or "[]")

            check(menu(paper) == ["Lock with LOCKET", "Lock for…", "Lock with a password", "Sign with LOCKET", "Check signature"], f"a plain file: lock, lock for, password, sign, check ({menu(paper)})")
            check(menu(tmp / "paper.txt.gpg") == ["Unlock (LOCKET)", "Check signature"] and menu(tmp / "paper.txt.sig") == ["Check signature"], "a locked file: unlock; a signature: check")

            call("locket", "file", "lock", str(paper))
            check(wait(lambda: fs().get("page") == "shards" and "no key yet" in fs().get("note", "")) and not (tmp / "paper.txt.gpg").exists(),
                  "locking before LOCKET has a key locks nothing and opens SHARDS, where one is made")
            time.sleep(1.2)
            subprocess.run(["grim", str(SHOTS / "locket-files-nokey.png")], env=env, check=True)
            call("locket", "makeKey")
            check(wait(lambda: len(fs().get("key", "")) == 40, 40), "MAKE LOCKET'S KEY: it has one")

            call("locket", "file", "lock", str(paper))
            check(wait(lambda: (tmp / "paper.txt.gpg").exists()) and paper.read_text() == "the original\n", "Lock with LOCKET: a .gpg beside the file, the original untouched")
            paper.rename(tmp / "kept.txt")
            call("locket", "file", "unlock", str(tmp / "paper.txt.gpg"))
            check(wait(lambda: paper.exists()) and paper.read_text() == "the original\n", "Unlock: the plain file is back beside it")

            call("locket", "file", "sign", str(paper))
            check(wait(lambda: (tmp / "paper.txt.sig").exists()), "Sign with LOCKET: a .sig beside the file")
            call("locket", "file", "verify", str(paper))
            check(wait(lambda: len(fs().get("checked", [])) == 1), "Check signature: the answer has its own section in SHARDS")
            c = (fs().get("checked") or [{}])[0]
            check(c.get("state") == "good" and c.get("fp") == fs().get("key") and "ReviSH LOCKET" in c.get("signer", "") and fs().get("page") == "shards",
                  f"it matches, and names the signer by the fingerprint its shard is drawn from ({c.get('state')}, {c.get('fp', '')[:8]}…)")
            time.sleep(1.2)
            subprocess.run(["grim", str(SHOTS / "locket-files-checked.png")], env=env, check=True)
            paper.write_text("changed afterwards\n")
            call("locket", "file", "verify", str(paper))
            check(wait(lambda: (fs().get("checked") or [{}])[0].get("state") == "bad"), "a file changed after it was signed: the signature does not match")
            paper.write_text("the original\n")

            call("locket", "importKey", str(tmp / "else.asc"))
            check(wait(lambda: fs().get("recipients") == ["Someone Else <else@example.org>"]), "someone's public key, imported, is among those a file can be locked for")
            report = tmp / "report.txt"
            report.write_text("for two\n")
            call("locket", "lockFor", str(report))
            check(wait(lambda: fs().get("lockFor") == [str(report)] and fs().get("page") == "shards"), "Lock for…: the panel asks for whom")
            call("locket", "chooseKey", "Someone Else <else@example.org>")
            time.sleep(1.2)
            subprocess.run(["grim", str(SHOTS / "locket-files-lockfor.png")], env=env, check=True)
            call("locket", "lockForChosen")
            check(wait(lambda: (tmp / "report.txt.gpg").exists()) and fs().get("lockFor") == [], "LOCK: the file is locked")
            opened = subprocess.run(["gpg", "--batch", "--quiet", "--pinentry-mode", "loopback", "--passphrase", "", "--decrypt", str(tmp / "report.txt.gpg")],
                                    env=their_env, capture_output=True, text=True).stdout
            mine = subprocess.run(["gpg", "--batch", "--quiet", "--pinentry-mode", "loopback", "--passphrase", "", "--decrypt", str(tmp / "report.txt.gpg")],
                                  env=dict(os.environ, GNUPGHOME=str(home)), capture_output=True, text=True).stdout
            check(opened == "for two\n" and mine == "for two\n", "they can open it with their key, and you with yours")
    finally:
        for h in (home, theirs):
            subprocess.run(["gpgconf", "--kill", "all"], env=dict(os.environ, GNUPGHOME=str(h)), capture_output=True)
    print("locket files: all good" if not fails else f"locket files: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
