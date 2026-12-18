"""Exercise the installed fish command (a wrapper of `zoriafs cli`) without mounting anything."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("fish"), "needs fish")
class Cli(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        home = Path(tmp.name)
        repo = home / "live checkout"
        link = home / ".local/bin/zoria"
        link.parent.mkdir(parents=True)
        script = repo / "scripts/zoria.fish"
        script.parent.mkdir(parents=True)
        shutil.copy(ROOT / "scripts/zoria.fish", script)
        shutil.copy(ROOT / "scripts/clipboard.sh", script.parent)
        link.symlink_to(script)
        # the command is the program (zoriafs cli, ROADMAP 8.5); its daemon's own commands go to a stand-in that
        # prints what it was given
        (repo / "bin").mkdir()
        shutil.copy(ROOT / "bin/zoriafs", repo / "bin/zoriafs")
        daemon = repo / "bin/daemon-stand-in"
        daemon.write_text('#!/bin/sh\nprintf "%s\\n" "$@"\n')
        daemon.chmod(0o755)
        for folder in ("conf.d", "completions"):
            target = home / ".config/fish" / folder
            target.mkdir(parents=True)
            shutil.copy(ROOT / "integrations/fish" / folder / "zoria.fish", target)
        self.mount = home / "custom mount"
        self.mount.mkdir()
        (self.mount / "README").write_text("test filesystem")
        (self.mount / "preset").write_text("ATTACHE")
        self.env = dict(HOME=str(home), PATH=f"{link.parent}:/usr/bin:/bin",
                        ZORIA_FS_MOUNT=str(self.mount), XDG_RUNTIME_DIR=str(home), ZORIA_DAEMON=str(daemon))

    def fish(self, cmd, code=0):
        result = subprocess.run(["fish", "-c", cmd], env=self.env, capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, code, result.stderr)
        return result.stdout.strip()

    def test_short_commands(self):
        self.assertEqual(self.fish("zoria p"), "ATTACHE")
        self.fish("zoria w 3")
        self.assertEqual(self.fish("zoria ws"), "3")
        (self.mount / "media").mkdir()
        self.fish("zoria m next")
        self.assertEqual((self.mount / "media/ctl").read_text().strip(), "next")
        (self.mount / "clip").mkdir()
        self.fish("zoria c set test")
        self.assertEqual(self.fish("zoria clip get"), "test")
        stub = Path(self.env["HOME"]) / ".local/bin/qs"
        stub.write_text('#!/bin/sh\nshift 2\nprintf "%s\\n" "$@"\n')
        stub.chmod(0o755)
        self.assertEqual(self.fish("zoria dl"), "ipc\ncall\ndownload\nlist")
        url = "https://example.org/a?x=3&y=4#test"
        for cmd in ("dl", "download add"):
            self.assertEqual(self.fish(f"zoria {cmd} '{url}'"), "ipc\ncall\ndownload\nadd\n" + url)
        self.fish("zoria dl add bad", 2)
        # no shell: Quickshell says "No running instances"; zoria says what that means
        stub.write_text('#!/bin/sh\necho "No running instances for x" >&2\nexit 255\n')
        for cmd, more in (("zoria dl", "Start a ZORIA session"), (f"zoria dl '{url}'", f"curl -LO '{url}'")):
            r = subprocess.run(["fish", "-c", cmd], env=self.env, capture_output=True, text=True, timeout=5)
            self.assertEqual(r.returncode, 1)
            self.assertIn("zoria grab: no shell", r.stderr)
            self.assertIn(more, r.stderr)
            self.assertNotIn("No running instances", r.stderr)

    def test_clipboard(self):
        clip = self.mount / "clip"
        clip.mkdir()
        (clip / "history").write_text("1\tpreview")
        self.assertEqual(self.fish("zoria clip history"), "1\tpreview")
        for live in (False, True):
            if live:
                self.env["WAYLAND_DISPLAY"] = "mock"
                for tool, cmd in [("wl-copy", 'cat > "$HOME/live"'), ("wl-paste", 'cat "$HOME/live"')]:
                    path = Path(self.env["HOME"]) / ".local/bin" / tool
                    path.write_text("#!/bin/sh\n" + cmd + "\n")
                    path.chmod(0o755)
            for value in ["a\nb\n\n", "żółć 🐇", "-n  x", ""]:
                self.env["VALUE"] = value
                for cmd in ['zoria clip set "$VALUE"', 'printf %s "$VALUE" | zoria clipboard set']:
                    self.fish(cmd)
                    result = subprocess.run(["zoria", "clip", "get"], env=self.env, capture_output=True, check=True)
                    self.assertEqual(result.stdout, value.encode())
            self.fish("zoria clip set one two")
            self.assertEqual(self.fish("zoria clip"), "one two")
            self.fish("zoria clip get extra", 2)
            self.fish("zoria clip invalid", 2)

    def test_commands(self):
        for file in ("workspace win/index win/current/ctl panels/index panels/net/ctl pins/index tasks/index "
                     "media/now nox/state locket/entries sonar/hosts ns/dev").split():
            path = self.mount / file
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(file)
        for cmd, expected in [("status", "test filesystem"), ("cat /preset", "ATTACHE"),
                              ("workspace", "workspace"), ("win", "win/index"), ("panel", "panels/index"),
                              ("pin", "pins/index"), ("task", "tasks/index"), ("media", "media/now"),
                              ("nox", "nox/state"), ("locket", "locket/entries"), ("sonar", "sonar/hosts"),
                              ("ns show dev", "ns/dev"), ("drive list", "drive\nls"),
                              ("wires check demo.json", "wires\ncheck\ndemo.json"),
                              ("9p write workspace 2", "9p\nwrite\nworkspace\n2"),
                              ("9p list", "9p\nls"), ("plumb abc", "styx\nabc"), ("styx abc", "styx\nabc")]:
            with self.subTest(cmd=cmd):
                self.assertEqual(self.fish("zoria " + cmd), expected)
        self.assertIn("README", self.fish("zoria ls"))
        self.assertIn("zoria", self.fish("zoria help"))
        for cmd, path, value in [("ws 3", "workspace", "3"), ("preset A B", "preset", "A B"),
                                 ("win min", "win/current/ctl", "minimize"), ("panel open net", "panels/net/ctl", "open"),
                                 ("task add abc", "tasks/new", "abc"), ("media next", "media/ctl", "next"),
                                 ("nox ask hello", "nox/ask", "hello"), ("locket lock file", "locket/ctl", "lock file"),
                                 ("sonar stage example", "sonar/ctl", "stage example")]:
            self.fish("zoria " + cmd)
            self.assertEqual((self.mount / path).read_text().strip(), value)
        drop = self.mount / "peers/mock/drop"
        drop.mkdir(parents=True)
        self.fish('zoria send mock "$ZORIA_FS_MOUNT/README"')
        self.assertEqual((drop / "README").read_text(), "test filesystem")
        self.fish("zoria pins add testapp")
        self.assertTrue((self.mount / "pins/testapp").exists())
        self.fish("zoria pins remove testapp")
        self.assertFalse((self.mount / "pins/testapp").exists())

    def test_live_without_mount(self):
        self.env.update(WAYLAND_DISPLAY="mock", ZORIA_FS=str(self.mount / "missing"))
        home = Path(self.env["HOME"])
        for name, body in {
            "wl-copy": 'if test "$1" = --clear; then : > "$HOME/live"; else cat > "$HOME/live"; fi',
            "wl-paste": 'cat "$HOME/live"',
            "cliphist": 'case "$1" in list) printf "7\\tpreview\\n";; decode) read id; test "$id" = 7 || exit 1; cat "$HOME/image";; esac'
        }.items():
            tool = home / ".local/bin" / name
            tool.write_text("#!/bin/sh\n" + body + "\n")
            tool.chmod(0o755)
        data = "aż 🐇\n".encode() * 200000
        subprocess.run(["zoria", "clip", "set"], input=data, env=self.env, check=True)
        self.assertEqual(subprocess.check_output(["zoria", "clip"], env=self.env), data)
        self.assertEqual(self.fish("zoria clipboard history"), "7\tpreview")
        image = b"\x89PNG\r\n\x1a\n\x00\xff"
        subprocess.run(["zoria", "clip", "set", "--type", "image/png"], input=image, env=self.env, check=True)
        self.assertEqual(subprocess.check_output(["zoria", "clip", "get", "--type", "image/png"], env=self.env), image)
        (home / "image").write_bytes(image)
        self.fish("zoria clip copy 7")
        self.fish("zoria clip copy 99", 1)
        self.assertEqual((home / "live").read_bytes(), image)
        self.fish("zoria clip clear")
        self.assertEqual((home / "live").read_bytes(), b"")
        self.assertFalse((self.mount / "missing").exists())

    def test_controls(self):
        for name in "win/5/ctl panels/net/ctl pins/app tasks/abc locket/keys sonar/listen sonar/firewall sonar/notifications media/ctl nox/ctl".split():
            path = self.mount / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(name)
        for group, actions, dest in [
            ("win", "focus max close nox minimize maximize", "win/5/ctl"),
            ("panels", "close toggle", "panels/net/ctl"),
            ("media", "play pause toggle prev previous", "media/ctl"),
            ("nox", "open stop reset mode:test workspace:test", "nox/ctl"),
            ("locket", "unlock:file sign:file verify:file copy:label lock-all", "locket/ctl"),
            ("sonar", "mute unmute open", "sonar/ctl")]:
            for op in actions.split():
                value = op.replace(":", " ")
                cmd = group + " " + value + {"win": " 5", "panels": " net"}.get(group, "")
                with self.subTest(cmd=cmd):
                    self.fish("zoria " + cmd)
                    self.assertEqual((self.mount / dest).read_text().strip(), "maximize" if op == "max" else value)
        for cmd in ["locket keys", "sonar listen", "sonar firewall", "sonar notifications"]:
            self.assertEqual(self.fish("zoria " + cmd), cmd.replace(" ", "/"))
        for direction, delta in (("up", -1), ("down", 1)):
            self.fish("zoria pin move app " + direction)
            self.assertEqual((self.mount / "pins/ctl").read_text().strip(), f"move app {delta}")
        self.fish("zoria tasks done ab")
        self.assertFalse((self.mount / "tasks/abc").exists())
        self.fish('zoria nox attach "$ZORIA_FS_MOUNT/README"')
        self.assertEqual((self.mount / "nox/attach").read_text().strip(), str(self.mount / "README"))
        self.assertEqual(self.fish("zoria ns list"), "ns\nlist")
        self.assertEqual(self.fish("zoria ns run dev -- true").splitlines(), ["ns","run","--mount",str(self.mount),"dev","--","true"])
        for cmd in ["ws 0", "workspace nonumber", "win noise", "panel open", "pins move app bad",
                    "task add", "nox attach", "locket lock", "media bad", "sonar block ip", "clip copy x",
                    "clip clear extra", "ns bad", "send", "cat", "unknown"]:
            with self.subTest(cmd=cmd):
                self.fish("zoria " + cmd, 2)

    def test_four_letter_interface(self):
        help_text = self.fish("zoria help")
        names = [line.split()[0] for line in help_text.split("Examples")[0].splitlines() if line.startswith("  ")]
        self.assertEqual(len(names), 31)
        self.assertIn("tapp", names)
        self.assertTrue({"vols", "time"} <= set(names))   # PipeWire volume and HOURGLASS through ZORIAFS
        self.assertIn("zoria tapp add", self.fish("zoria help tapp"))
        self.assertEqual(len(set(names)), len(names))
        for name in names:
            self.assertRegex(name, "^[a-z]{4}$")
        self.assertEqual(self.fish("zoria --help"), help_text)
        self.assertEqual(self.fish("zoria help m"), self.fish("zoria help tune"))
        self.assertIn("zoria clip save", self.fish("zoria help clip"))
        self.fish("zoria help absent", 2)
        for group, actions in [("", names), ("tune ", ["info", "play", "hold", "flip", "next", "prev"]),
                               ("clip ", ["read", "save", "hist", "copy", "wipe"])]:
            out = self.fish(f'complete -C "zoria {group}"')
            self.assertEqual({line.split("\t")[0] for line in out.splitlines()}, set(actions))

    def test_four_letter_dispatch(self):
        for name in ("media/ctl", "clip/now", "win/current/ctl", "panels/net/ctl", "tasks/new"):
            path = self.mount / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        for cmd, dest, value in [("desk 2", "workspace", "2"), ("look CIRRUS", "preset", "CIRRUS"),
                                 ("wins hide", "win/current/ctl", "minimize"),
                                 ("pane flip net", "panels/net/ctl", "toggle"),
                                 ("tune hold", "media/ctl", "pause"), ("task make read", "tasks/new", "read")]:
            self.fish("zoria " + cmd)
            self.assertEqual((self.mount / dest).read_text().strip(), value)
        self.assertEqual(self.fish("zoria read preset"), "CIRRUS")
        self.assertEqual(self.fish("echo save | zoria clip save; zoria clip read"), "save")
        self.assertEqual(self.fish("zoria disk --host example read list"), "drive\n--host\nexample\ncat\nlist")
        self.assertEqual(self.fish("zoria nine send workspace 2"), "9p\nwrite\nworkspace\n2")
        self.assertEqual(self.fish("zoria wire lint view"), "wires\ncheck\nview")

    def test_function_and_completion(self):
        self.assertEqual(self.fish("functions -q zoria; and zoria preset"), "ATTACHE")
        self.assertEqual(self.fish("source ~/.config/fish/completions/zoria.fish; __zoria_mnt"), str(self.mount))
        self.env["PATH"] = "/usr/bin:/bin"
        self.assertEqual(self.fish("zoria preset"), "ATTACHE")

    def test_symlink_and_arguments(self):
        self.assertEqual(self.fish("zoria mount --fg").splitlines(), ["serve", "--mount", str(self.mount)])
        self.assertEqual(self.fish("zoria unmount").splitlines(), ["unmount", str(self.mount)])
        self.assertEqual(self.fish("zoria unmount 'a b'").splitlines(), ["unmount", "a b"])
        self.fish("zoria unmount a b", 2)

    def test_doctor_is_read_only(self):
        self.assertIn("Desktop filesystem readable", self.fish("zoria doctor"))
        self.env["ZORIA_FS"] = str(self.mount / "absent")
        self.assertIn(self.env["ZORIA_FS"], self.fish("zoria doctor", 1))
        self.assertFalse(Path(self.env["ZORIA_FS"]).exists())


if __name__ == "__main__":
    unittest.main()
