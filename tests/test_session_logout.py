"""SDDM handoff and quick re-login. No test can reach the real loginctl or compositor."""
import os
from pathlib import Path
import signal
import shutil
import subprocess
import tempfile
import unittest

SCRIPTS = Path(__file__).resolve().parents[1] / "scripts"


class Logout(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.log = self.root / "calls"
        self.scripts = self.root / "scripts"
        self.scripts.mkdir()
        (self.root / "bin").mkdir()
        for name in ("logout.sh", "hypr-dispatch.sh"):
            shutil.copy(SCRIPTS / name, self.scripts)
        helper = self.root / "bin/revish-helper"
        helper.write_text('#!/bin/sh\necho "helper $*" >> "$CALLS"\nexit "${HELPER_RESULT:-0}"\n')
        helper.chmod(0o755)
        self.env = dict(PATH=tmp.name, CALLS=str(self.log), REVISH_REAL_SESSION="1")
        for cmd in ("dirname", "grep", "sh"):
            (self.root / cmd).symlink_to("/usr/bin/" + cmd)
        for cmd in ("loginctl", "hyprctl", "labwc", "notify-send"):
            stub = self.root / cmd
            stub.write_text("""#!/bin/sh
echo "${0##*/} $*" >> "$CALLS"
case "$1" in
    show-session) echo "${SID-42}" ;;
    dispatch) echo "${ANSWER-ok}" ;;
esac
""")
            stub.chmod(0o755)

    def invoke(self, backend, status=0, **env):
        self.log.write_text("")
        result = subprocess.run(["/bin/sh", self.scripts / "logout.sh", backend],
                                env={**self.env, **env}, capture_output=True, text=True, timeout=3)
        self.assertEqual(result.returncode, status, result.stderr)
        return self.log.read_text().splitlines()

    def test_native_dispatch(self):
        self.assertEqual(self.invoke("labwc"), ["labwc --exit"])
        self.assertEqual(self.invoke("hyprland"), ["hyprctl dispatch hl.dsp.exit()"])
        self.assertEqual(self.invoke("other", 2), [])

    def test_hyprland_reports_rejected_dispatch(self):
        calls = self.invoke("hyprland", 1, ANSWER="Invalid dispatcher")
        self.assertEqual(calls[:2], ["hyprctl dispatch hl.dsp.exit()", "hyprctl dispatch exit"])
        self.assertTrue(calls[2].startswith("notify-send "))

    def test_wayfire_uses_own_session_even_when_xdg_is_missing(self):
        for sid in ("", "42", "c7"):
            own = sid or "42"
            self.assertEqual(self.invoke("wayfire", XDG_SESSION_ID=sid, SID=own),
                             ["loginctl show-session self --property=Id --value",
                              "helper wf logout " + own])

    def test_helper_failure_does_not_terminate_sddm(self):
        calls = self.invoke("wayfire", 1, HELPER_RESULT="1")
        self.assertIn("helper wf logout 42", calls)
        self.assertTrue(calls[-1].startswith("notify-send "))
        self.assertFalse(any("terminate-session" in line for line in calls))

    def test_refuse_mismatched_unknown_and_nested_sessions(self):
        for env in (dict(REVISH_TEST="1"), dict(REVISH_REAL_SESSION=""),
                    dict(XDG_SESSION_ID="9"), dict(SID=""), dict(SID="--all"), dict(SID="4 5")):
            calls = self.invoke("wayfire", 1, **env)
            self.assertFalse(any("terminate-session" in line or line.startswith("helper ") for line in calls))
            if "REVISH_TEST" in env:
                self.assertEqual(calls, [])


class WayfirePeer(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++"), "needs the helper compiler")
    def test_only_the_expected_wayfire_peer_receives_a_signal(self):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "wayfire_logout"
            subprocess.run(["c++", "-std=c++17", "-I.", "-ffunction-sections", "-fdata-sections",
                            "-Wl,--gc-sections", "-Wl,--wrap=syscall", "-Wl,--wrap=getsockopt",
                            "tests/wayfire_logout.cpp", "-o", binary], cwd=SCRIPTS.parent, check=True, timeout=60)
            subprocess.run([binary], check=True, timeout=5)


class Supervisor(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.display = self.root / "wayland-0"
        self.display.touch()  # a stand-in with a real device and inode
        self.env = dict(PATH="/usr/bin", XDG_RUNTIME_DIR=tmp.name, WAYLAND_DISPLAY=self.display.name)
        self.init = 'set -u; . "$1"; revish_session_init || exit 7; '

    def cmd(self, body):
        return ["/bin/sh", "-c", self.init + body, "test", SCRIPTS / "session-common.sh"]

    def test_same_display_name_different_session(self):
        result = subprocess.run(self.cmd('''
            revish_session_alive || exit 1
            revish_shell_started
            revish_shell_ended
            mv wayland-0 old
            touch wayland-0
            if revish_session_alive; then exit 2; fi
            sh -c '. "$1"; revish_session_init && revish_session_alive' sh "$1"
        '''), cwd=self.root, env=self.env, timeout=4)
        self.assertEqual(result.returncode, 0)
        self.assertFalse(list(self.root.glob("revish-quick-exits*")))

    def test_clean_restart_breaks_crash_streak(self):
        result = subprocess.run(self.cmd('''
            for code in 139 0 0 1 1 0; do
                revish_shell_started
                revish_shell_ended "$code"
                echo "$REVISH_SAFE"
            done
        '''), env=self.env, capture_output=True, text=True, timeout=4)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines(), ["0", "0", "0", "0", "1", "0"])

    def test_stale_socket_after_server_crash(self):
        self.display.with_suffix(".lock").write_text("   2147483647\n")
        result = subprocess.run(self.cmd("revish_session_alive"), env=self.env, timeout=4)
        self.assertEqual(result.returncode, 1)

    def test_shutdown_and_lock_release(self):
        # The child reports inherited descriptors before the supervisor waits.
        body = '''
            start sh -c 'if [ -e /proc/self/fd/9 ]; then echo leaked; else echo ready; fi; exec sleep 6'
            wait $!
            echo restarted
        '''
        with subprocess.Popen(self.cmd(body), cwd=self.root, env=self.env, stdout=subprocess.PIPE,
                              text=True, start_new_session=True) as proc:
            try:
                self.assertEqual(proc.stdout.readline().strip(), "ready")
                self.assertEqual(subprocess.run(self.cmd(":"), env=self.env, timeout=3).returncode, 7)
                proc.terminate()
                self.assertEqual(proc.communicate(timeout=3)[0], "")
                self.assertEqual(proc.returncode, 0)
                self.assertEqual(subprocess.run(self.cmd(":"), env=self.env, timeout=3).returncode, 0)
            finally:
                if proc.poll() is None:
                    os.killpg(proc.pid, signal.SIGKILL)


if __name__ == "__main__":
    unittest.main()
