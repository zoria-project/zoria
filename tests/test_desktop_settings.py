"""Desktop settings: which desktop this is, the idle policy, and the SYSTEM page's settings (revish-helper system and labwc).
Programs the helper would run (localectl, kwriteconfig6, labwc --reconfigure …) are stand-ins on a PATH of the test's own,
which log every call: nothing of the machine is read or changed."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/revish-helper"
sys.path.insert(0, str(ROOT / "tests/shim"))
from desktop_settings import backend, idle_policy  # noqa: E402


def fake_programs(tmp, **programs):
    """A bin folder with stand-ins (name -> shell body); each call is appended to tmp/calls."""
    folder, log = Path(tmp) / "bin", Path(tmp) / "calls"
    folder.mkdir(exist_ok=True)
    for name, body in programs.items():
        script = folder / name
        script.write_text(f'#!/bin/sh\necho "{name} $*" >> "{log}"\n{body}\n')
        script.chmod(0o755)
    return str(folder), log


def helper(tmp, *args, compositor="labwc", path=None, extra=None):
    env = {"HOME": tmp, "XDG_CONFIG_HOME": tmp, "REVISH_BASE_CONFIG_HOME": tmp, "REVISH_LABWC_CONFIG": tmp + "/labwc",
           "REVISH_COMPOSITOR": compositor, "PATH": path or str(Path(tmp) / "nothing"), "LANG": "en_US.UTF-8", **(extra or {})}
    return subprocess.run([str(HELPER), *args], env=env, capture_output=True, text=True)


def calls(log):
    return log.read_text().splitlines() if log.exists() else []


class DesktopSettingsTests(unittest.TestCase):
    def test_explicit_backend_overrides_session_and_unknown_is_preserved(self):
        self.assertEqual(backend({"XDG_CURRENT_DESKTOP": "LABWC"}), "labwc")
        self.assertEqual(backend({"REVISH_COMPOSITOR": "kwin", "XDG_CURRENT_DESKTOP": "labwc"}), "kwin")
        self.assertEqual(backend({"REVISH_COMPOSITOR": "hyprland"}), "hyprland")

    def test_policy_sources_units_and_disabling(self):
        self.assertEqual(idle_policy({})["lock_seconds"], 600)
        self.assertEqual(idle_policy({}, True)["suspend_seconds"], 900)
        self.assertEqual(idle_policy({}, True, True)["suspend_seconds"], 300)
        self.assertEqual(idle_policy({}, False, True)["suspend_seconds"], 0)
        self.assertEqual(idle_policy({"autoLock": False, "lockOnResume": False})["lock_seconds"], 0)
        self.assertFalse(idle_policy({"lockOnResume": False})["lock_before_sleep"])

    def test_policy_rejects_corrupt_values(self):
        for key, value in (("autoLock", "false"), ("lockTimeout", 0), ("acSuspend", -1), ("batterySuspend", float("nan"))):
            with self.subTest(key=key), self.assertRaises(ValueError):
                idle_policy({key: value})

    def test_native_schema_never_depends_on_legacy_keys(self):
        # labwc's own settings, with keys an older ReviSH wrote; the power and time services are not there
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "revish").mkdir()
            (Path(tmp) / "revish/labwc.json").write_text(json.dumps({"sessionRestore": "unexpected", "locale": "pl_PL.UTF-8"}))
            r = helper(tmp, "system", "read")
            self.assertEqual(r.returncode, 0, r.stderr)
            data = json.loads(r.stdout)
        fields = {f["key"]: f for f in data["fields"]}
        self.assertEqual(data["backend"], "labwc")
        self.assertNotIn("sessionRestore", fields)
        self.assertEqual(fields["focusPolicy"]["options"], ["ClickToFocus", "FocusFollowsMouse"])
        self.assertEqual(fields["batterySuspend"]["applies"], "idle")
        self.assertEqual(fields["locale"]["value"], "pl_PL.UTF-8")
        self.assertTrue(data["errors"])

    def test_persisted_locale_can_be_changed_again(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "revish").mkdir()
            (Path(tmp) / "revish/labwc.json").write_text(json.dumps({"locale": "en_US.UTF-8"}))
            path, log = fake_programs(tmp, locale="echo C.UTF-8; echo pl_PL.utf8", labwc="exit 0")
            r = helper(tmp, "system", "set", "locale", '"pl_PL.UTF-8"', path=path)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(json.loads((Path(tmp) / "revish/labwc.json").read_text())["locale"], "pl_PL.UTF-8")
            self.assertIn("locale -a", calls(log))

    def test_unsupported_backend_does_not_write_kde_settings(self):
        with tempfile.TemporaryDirectory() as tmp:
            path, log = fake_programs(tmp, kwriteconfig6="exit 0", qdbus6="exit 0")
            r = helper(tmp, "system", "set", "autoLock", "true", compositor="hyprland", path=path)
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("unavailable on hyprland", r.stderr)
            self.assertEqual(calls(log), [])

    def test_idle_write_persists_without_rendering_or_reloading_compositor(self):
        with tempfile.TemporaryDirectory() as tmp:
            path, log = fake_programs(tmp, labwc="exit 0", kill="exit 0")
            r = helper(tmp, "labwc", "set", "acSuspend", "1200", path=path, extra={"LABWC_PID": "123"})
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(json.loads((Path(tmp) / "revish/labwc.json").read_text())["acSuspend"], 1200)
            self.assertFalse((Path(tmp) / "labwc/rc.xml").exists())                   # not rendered
            self.assertEqual(calls(log), [])                                           # and labwc not reconfigured


if __name__ == "__main__":
    unittest.main()
