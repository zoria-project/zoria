"""LOCKET's files (ROADMAP 21; scripts/locket-files.sh): lock, unlock, sign, check a signature, lock for someone else,
import a key. gpg does the work, on a GNUPGHOME made for each test: never ~/.gnupg, never the user's keys."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/locket-files.sh"


@unittest.skipUnless(shutil.which("gpg"), "gpg is not installed")
class Files(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="rl-")          # short: gpg-agent's socket path has a limit
        self.dir = Path(self.tmp.name)
        self.home = self.dir / "gpg"
        self.home.mkdir(mode=0o700)
        self.env = dict(os.environ, ZORIA_TEST="1", GNUPGHOME=str(self.home))
        self.homes = [self.home]
        self.file = self.dir / "paper.txt"
        self.file.write_text("the original\n")

    def tearDown(self):
        for h in self.homes:
            subprocess.run(["gpgconf", "--kill", "all"], env=dict(os.environ, GNUPGHOME=str(h)), capture_output=True)
        self.tmp.cleanup()

    def run_(self, *args, env=None, stdin=None):
        return subprocess.run(["sh", str(SCRIPT), *args], env=env or self.env, capture_output=True, text=True, timeout=120, input=stdin)

    def key(self, make=True):
        return json.loads(self.run_("key", *(["--make"] if make else [])).stdout or "{}")

    def test_a_test_never_reaches_the_users_keys(self):
        for home in (None, str(Path.home() / ".gnupg")):
            env = dict(self.env)
            env.pop("GNUPGHOME")
            if home:
                env["GNUPGHOME"] = home
            r = self.run_("key", env=env)
            self.assertEqual((r.returncode, r.stdout), (1, ""), home)
            self.assertIn("refusing", r.stderr)

    def test_its_key_is_made_once_and_only_when_asked(self):
        self.assertEqual(self.key(make=False), {})
        r = self.run_("lock", str(self.file))
        self.assertEqual(r.returncode, 3)                       # no key yet: nothing is made behind your back
        self.assertIn("no key yet", r.stdout)
        self.assertFalse(Path(str(self.file) + ".gpg").exists())
        first = self.key()
        self.assertEqual((len(first["fp"]), first["uid"]), (40, "ZORIA LOCKET"))
        self.assertEqual(self.key()["fp"], first["fp"])         # asked again: the same key

    def test_lock_and_unlock_leave_the_original_and_never_overwrite(self):
        self.key()
        r = self.run_("lock", str(self.file))
        locked = Path(str(self.file) + ".gpg")
        self.assertEqual((r.returncode, r.stdout.strip()), (0, f"ok lock {locked}"))
        self.assertEqual(self.file.read_text(), "the original\n")
        self.assertNotIn(b"the original", locked.read_bytes())
        self.assertEqual(self.run_("lock", str(self.file)).stdout.strip(), f"ok lock {self.dir / 'paper.txt (2).gpg'}")
        r = self.run_("unlock", str(locked))
        back = self.dir / "paper (2).txt"                       # paper.txt is there: the copy takes the next name
        self.assertEqual((r.returncode, r.stdout.strip()), (0, f"ok unlock {back}"))
        self.assertEqual((back.read_text(), self.file.read_text()), ("the original\n", "the original\n"))

    def test_a_password_alone_locks_too(self):
        env = dict(self.env, ZORIA_LOCKET_TEST_PASSWORD="correct horse")
        self.assertEqual(self.run_("lock", "--password", str(self.file), env=env).returncode, 0)       # no key needed
        locked = Path(str(self.file) + ".gpg")
        self.file.unlink()
        self.assertEqual(self.run_("unlock", str(locked), env=dict(env, ZORIA_LOCKET_TEST_PASSWORD="wrong")).returncode, 1)
        self.assertFalse(self.file.exists())                    # a failed unlock leaves no half file
        self.assertEqual(self.run_("unlock", str(locked), env=env).returncode, 0)
        self.assertEqual(self.file.read_text(), "the original\n")

    def test_sign_and_check(self):
        fp = self.key()["fp"]
        r = self.run_("sign", str(self.file))
        sig = Path(str(self.file) + ".sig")
        self.assertEqual((r.returncode, r.stdout.strip()), (0, f"ok sign {sig}"))
        for target in (self.file, sig):                         # the file or its signature: the same answer
            r = self.run_("verify", str(target))
            v = json.loads(r.stdout)
            self.assertEqual((r.returncode, v["state"], v["fp"], v["trust"]), (0, "good", fp, "ultimate"), target)
            self.assertIn("ZORIA LOCKET", v["signer"])
        self.file.write_text("changed afterwards\n")
        r = self.run_("verify", str(self.file))
        self.assertEqual((r.returncode, json.loads(r.stdout)["state"]), (1, "bad"))
        other = self.dir / "unsigned.txt"
        other.write_text("x")
        r = self.run_("verify", str(other))
        self.assertEqual((r.returncode, json.loads(r.stdout)["state"]), (1, "none"))

    def test_lock_for_someone_else_after_importing_their_key(self):
        mine = self.key()["fp"]
        theirs_home = self.dir / "theirs"
        theirs_home.mkdir(mode=0o700)
        self.homes.append(theirs_home)
        their_env = dict(os.environ, GNUPGHOME=str(theirs_home))
        subprocess.run(["gpg", "--batch", "--quiet", "--pinentry-mode", "loopback", "--passphrase", "", "--quick-generate-key", "Someone Else <else@example.org>",
                        "default", "default", "never"], env=their_env, check=True, capture_output=True)
        pub = subprocess.run(["gpg", "--batch", "--armor", "--export", "else@example.org"], env=their_env, check=True, capture_output=True, text=True).stdout
        self.assertEqual(self.run_("import", "-", stdin="not a key").returncode, 1)
        r = self.run_("import", "-", stdin=pub)
        self.assertEqual((r.returncode, r.stdout.strip()), (0, "ok import Someone Else <else@example.org>"))
        keys = [json.loads(line) for line in self.run_("recipients").stdout.splitlines()]
        self.assertEqual(sorted(k["uid"] for k in keys), ["Someone Else <else@example.org>", "ZORIA LOCKET"])
        theirs = next(k["fp"] for k in keys if k["uid"].startswith("Someone"))
        self.assertEqual(self.run_("lock", "--for", "0000000000000000000000000000000000000000", str(self.file)).returncode, 1)     # a key gpg does not have
        self.assertEqual(self.run_("lock", "--for", theirs, str(self.file)).returncode, 0)
        locked = Path(str(self.file) + ".gpg")
        opened = subprocess.run(["gpg", "--batch", "--quiet", "--pinentry-mode", "loopback", "--passphrase", "", "--decrypt", str(locked)],
                                env=their_env, capture_output=True, text=True)
        self.assertEqual(opened.stdout, "the original\n")       # they can open it
        self.file.unlink()
        self.assertEqual(self.run_("unlock", str(locked)).returncode, 0)                    # and so can you: your key is always among them
        self.assertEqual(self.file.read_text(), "the original\n")
        self.assertNotEqual(mine, theirs)
        # a file locked only for them cannot be opened here, and says so
        only = self.dir / "only.txt"
        only.write_text("theirs alone")
        subprocess.run(["gpg", "--batch", "--quiet", "--trust-model", "always", "-r", theirs, "--encrypt", "-o", str(only) + ".gpg", str(only)], env=self.env, check=True)
        only.unlink()
        r = self.run_("unlock", str(only) + ".gpg")
        self.assertEqual(r.returncode, 1)
        self.assertIn("could not be opened", r.stdout)
        self.assertFalse(only.exists())


    def test_the_key_made_in_lockets_own_window_is_found(self):
        subprocess.run(["gpg", "--batch", "--quiet", "--pinentry-mode", "loopback", "--passphrase", "", "--quick-generate-key", "LOCKET", "default", "default", "never"],
                       env=self.env, check=True, capture_output=True)
        key = json.loads(self.run_("key").stdout)
        self.assertEqual((len(key["fp"]), key["uid"]), (40, "LOCKET"))


if __name__ == "__main__":
    unittest.main()
