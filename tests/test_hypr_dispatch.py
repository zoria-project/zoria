"""scripts/hypr-dispatch.sh: Lua form first, classic form when Lua is refused; --is-lua tells which (fake hyprctl)."""
import os
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "scripts/hypr-dispatch.sh"
KWIN = ROOT / "scripts/kwin.sh"

# A fake hyprctl. LUA=1 behaves like a hyprland.lua session (Lua expressions answer "ok", classic names are refused),
# LUA=0 like a hyprland.conf one. Every dispatch is appended to $CALLS.
FAKE = """#!/bin/sh
[ "$1" = dispatch ] || exit 0
shift
echo "$*" >> "$CALLS"
case "$1" in
    hl.dsp.*) [ "$LUA" = 1 ] && echo ok || echo "Invalid dispatcher" ;;
    *)        [ "$LUA" = 1 ] && echo "Invalid dispatcher" || echo ok ;;
esac
"""


class HyprDispatchTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        bin_dir = Path(self.tmp.name) / "bin"
        bin_dir.mkdir()
        fake = bin_dir / "hyprctl"
        fake.write_text(FAKE)
        fake.chmod(fake.stat().st_mode | stat.S_IXUSR)
        self.calls = Path(self.tmp.name) / "calls"
        self.base = dict(os.environ, PATH=f"{bin_dir}:{os.environ['PATH']}", CALLS=str(self.calls))

    def run_helper(self, lua, *args, script=HELPER, env_extra=None):
        env = dict(self.base, LUA="1" if lua else "0", **(env_extra or {}))
        result = subprocess.run(["sh", str(script), *args], env=env, capture_output=True, text=True)
        calls = self.calls.read_text().splitlines() if self.calls.exists() else []
        self.calls.unlink(missing_ok=True)
        return result, calls

    def test_lua_session_sends_only_the_lua_form(self):
        result, calls = self.run_helper(True, "hl.dsp.exit()", "exit")
        self.assertEqual(result.returncode, 0)
        self.assertEqual(calls, ["hl.dsp.exit()"])

    def test_classic_session_falls_back_to_the_classic_form(self):
        result, calls = self.run_helper(False, "hl.dsp.focus({ workspace = 3 })", "workspace", "3")
        self.assertEqual(calls, ["hl.dsp.focus({ workspace = 3 })", "workspace 3"])

    def test_is_lua_tells_the_two_apart(self):
        self.assertEqual(self.run_helper(True, "--is-lua")[0].returncode, 0)
        self.assertNotEqual(self.run_helper(False, "--is-lua")[0].returncode, 0)

    def test_usage_error(self):
        self.assertEqual(self.run_helper(True, "only-one")[0].returncode, 2)

    def test_the_pager_switch_goes_through_the_helper(self):
        _, calls = self.run_helper(False, "switch", "3", script=KWIN, env_extra={"REVISH_COMPOSITOR": "hyprland"})
        self.assertEqual(calls, ["hl.dsp.focus({ workspace = 3 })", "workspace 3"])
        _, calls = self.run_helper(True, "switch", "2", script=KWIN, env_extra={"REVISH_COMPOSITOR": "hyprland"})
        self.assertEqual(calls, ["hl.dsp.focus({ workspace = 2 })"])


if __name__ == "__main__":
    unittest.main()
