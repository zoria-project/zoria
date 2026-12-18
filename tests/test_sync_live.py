"""zoria-helper sync-live (tools/helper/synclive.cpp, scripts/sync-live.sh) between two made-up checkouts at the same
commit: the source has work not yet committed, the destination is the "running" one. The helper is copied into the
source's bin/, so it takes that checkout for its own; `qs` is a stub that answers IPC from a file. Nothing of the
desktop is touched: HOME, XDG_CONFIG_HOME and PATH are the test's own."""
import json
import os
import shutil
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/zoria-helper"

FILES = {
    "shell.qml": "ShellRoot {}\n",
    "components/Box.qml": "Item {}\n",
    "services/Clipboard.qml": "Item {}\n",
    "modules/bar/Bar.qml": "Item {}\n",
    "modules/desktop/Desk.qml": "Item {}\n",
    "tools/fs/nodes.hpp": "// tree\n",
    "tools/helper/x.cpp": "int x;\n",
    "scripts/zoria.fish": "#!/usr/bin/env fish\n",
    "integrations/fish/conf.d/zoria.fish": "# conf.d/zoria.fish\nset -g a 1\n",
    "integrations/fish/completions/zoria.fish": "# completions/zoria.fish\n",
    "presets/index.json": "[]\n",
    "scripts/session-common.sh": ": common\n",
    "scripts/start-session.sh": "#!/bin/sh\n: start\n",
    "scripts/session.sh": "#!/bin/sh\n: session\n",
    "tests/t.py": "# never copied\n",
}
QS = r'''#!/bin/sh
# qs stub: "list --all" prints $SYNC_QS_LIST; ipc calls are logged; inspect answers from $SYNC_QS_STATE
echo "$*" >> "$SYNC_QS_LOG"
case "$*" in
  "list --all") cat "$SYNC_QS_LIST" ;;
  *"ipc call action inspect") cat "$SYNC_QS_STATE" ;;
  *"ipc call action run ui:reload") sed 's/"loadedAt": *1/"loadedAt": 2/' "$SYNC_QS_STATE" > "$SYNC_QS_STATE.new" && mv "$SYNC_QS_STATE.new" "$SYNC_QS_STATE" ;;
esac
'''


def git(cwd, *args):
    env = {**os.environ, "GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@example.org", "GIT_COMMITTER_NAME": "t",
           "GIT_COMMITTER_EMAIL": "t@example.org"}
    return subprocess.run(["git", "-C", str(cwd), *args], check=True, capture_output=True, text=True, env=env).stdout


class SyncLive(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="zoria-sync-")
        t = Path(self.tmp.name)
        self.src, self.dest, self.home = t / "src", t / "dest", t / "home"
        for name, text in FILES.items():
            (self.src / name).parent.mkdir(parents=True, exist_ok=True)
            (self.src / name).write_text(text)
        for script in ("build-helper.sh", "build-fs.sh", "build-apps.sh", "build-imaging.sh"):
            (self.src / "scripts" / script).write_text('echo "$0 $*" >> "$SYNC_BUILD_LOG"\n')
        git(self.src, "init", "-q", "-b", "main")
        git(self.src, "add", "-A")
        git(self.src, "commit", "-q", "-m", "base")
        git(t, "clone", "-q", str(self.src), str(self.dest))
        (self.src / "bin").mkdir()
        shutil.copy2(HELPER, self.src / "bin/zoria-helper")
        (self.src / "bin/zoriafs").write_text("new fs\n")
        tools = t / "tools"
        tools.mkdir()
        (tools / "qs").write_text(QS)
        (tools / "qs").chmod(0o755)
        self.home.mkdir()
        self.log, self.builds, self.state, self.list = t / "qs.log", t / "builds.log", t / "state.json", t / "qs-list"
        self.state.write_text(json.dumps({"backend": "wayfire", "loadedAt": 1, "settingsReady": True, "settingsError": ""}))
        self.list.write_text("")
        self.env = {"HOME": str(self.home), "XDG_CONFIG_HOME": str(self.home / ".config"), "PATH": f"{tools}:/usr/bin:/bin",
                    "SYNC_QS_LOG": str(self.log), "SYNC_QS_STATE": str(self.state), "SYNC_QS_LIST": str(self.list),
                    "SYNC_BUILD_LOG": str(self.builds), "TERM": "dumb"}

    def tearDown(self):
        self.tmp.cleanup()

    def sync(self, *args, ok=True):
        r = subprocess.run([str(self.src / "bin/zoria-helper"), "sync-live", *args], capture_output=True, text=True, env=self.env, timeout=60)
        if ok:
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r

    def change(self, name, text):
        (self.src / name).parent.mkdir(parents=True, exist_ok=True)
        (self.src / name).write_text(text)

    def test_list_never_writes_or_contacts_ipc(self):
        self.change("modules/bar/Bar.qml", "Item { id: changed }\n")
        self.change("tests/t.py", "# changed, never copied\n")
        r = self.sync(str(self.dest), "--list")
        self.assertIn("modules/bar/Bar.qml", r.stdout)
        self.assertNotIn("tests/t.py", r.stdout)
        self.assertNotIn("bin/", r.stdout)
        self.assertEqual((self.dest / "modules/bar/Bar.qml").read_text(), "Item {}\n")
        self.assertFalse(self.log.exists())

    def test_order_components_first_shell_last(self):
        for name in ("shell.qml", "modules/bar/Bar.qml", "components/Box.qml", "services/Clipboard.qml", "scripts/session.sh"):
            self.change(name, (self.src / name).read_text() + "// changed\n")
        listed = [ln.strip() for ln in self.sync(str(self.dest), "--list").stdout.splitlines() if ln.startswith("  ") and "/" in ln or ln.strip() == "shell.qml"]
        self.assertEqual(listed, ["scripts/session.sh", "components/Box.qml", "services/Clipboard.qml", "modules/bar/Bar.qml", "shell.qml"])

    def test_copy_and_refuse_edits_but_not_its_own_copies(self):
        self.change("integrations/fish/conf.d/zoria.fish", "# conf.d/zoria.fish\nset -g a 2\n")
        self.sync(str(self.dest), "--fish-only")
        self.assertEqual((self.dest / "integrations/fish/conf.d/zoria.fish").read_text(), "# conf.d/zoria.fish\nset -g a 2\n")
        # its own copy, dirty in the destination's git, is replaced by the next version
        self.change("integrations/fish/conf.d/zoria.fish", "# conf.d/zoria.fish\nset -g a 3\n")
        self.sync(str(self.dest), "--fish-only")
        self.assertIn("a 3", (self.dest / "integrations/fish/conf.d/zoria.fish").read_text())
        # an edit made there is not
        (self.dest / "scripts/zoria.fish").write_text("# my own edit\n")
        self.change("scripts/zoria.fish", "#!/usr/bin/env fish\n# new\n")
        r = self.sync(str(self.dest), "--fish-only", ok=False)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("Local changes at", r.stderr)
        self.assertEqual((self.dest / "scripts/zoria.fish").read_text(), "# my own edit\n")

    def test_different_commits_stop(self):
        (self.dest / "extra").write_text("x")
        git(self.dest, "add", "extra")
        git(self.dest, "commit", "-q", "-m", "other")
        r = self.sync(str(self.dest), "--list", ok=False)
        self.assertIn("different base commits", r.stderr)

    def test_fish_copies_unmodified_only_and_never_links(self):
        cfg = self.home / ".config"
        mine = cfg / "fish/conf.d/zoria.fish"
        mine.parent.mkdir(parents=True)
        mine.write_text(FILES["integrations/fish/conf.d/zoria.fish"])      # as the installer left it
        prof = cfg / "zoria/profiles/native/fish/completions/zoria.fish"
        prof.parent.mkdir(parents=True)
        prof.symlink_to(self.src / "integrations/fish/completions/zoria.fish")
        self.change("integrations/fish/conf.d/zoria.fish", "# conf.d/zoria.fish\nset -g a 9\n")
        self.change("integrations/fish/completions/zoria.fish", "# completions/zoria.fish\n# new\n")
        self.sync(str(self.dest), "--fish-only")
        self.assertIn("a 9", mine.read_text())
        self.assertTrue(prof.is_symlink())
        mine.write_text("# conf.d/zoria.fish\n# I changed this\n")
        self.change("integrations/fish/conf.d/zoria.fish", "# conf.d/zoria.fish\nset -g a 10\n")
        self.assertIn("Local changes at " + str(mine), self.sync(str(self.dest), "--fish-only", ok=False).stderr)

    def test_fs_only_builds_before_copying(self):
        self.change("tools/fs/nodes.hpp", "// tree, changed\n")
        self.sync(str(self.dest), "--fs-only")
        self.assertIn("build-fs.sh --if-stale", self.builds.read_text())
        self.assertEqual((self.dest / "bin/zoriafs").read_text(), "new fs\n")
        self.assertEqual((self.dest / "tools/fs/nodes.hpp").read_text(), "// tree, changed\n")
        self.assertNotIn("Bar.qml", self.sync(str(self.dest), "--fs-only", "--list").stdout)

    def test_synced_cpp_keeps_its_time(self):
        self.change("tools/helper/x.cpp", "int x = 1;\n")
        os.utime(self.src / "tools/helper/x.cpp", (100, 100))
        self.sync(str(self.dest), "--desktop-menu")
        self.assertEqual((self.dest / "tools/helper/x.cpp").stat().st_mtime, 100)

    def test_login_repair_checks_the_scripts_first(self):
        (self.dest / "bin").mkdir()
        (self.dest / "bin/zoria-helper").write_text("#!/bin/sh\n")
        (self.dest / "bin/zoria-helper").chmod(0o755)
        self.change("scripts/session.sh", "#!/bin/sh\nif then\n")
        r = self.sync("--repair-login", str(self.dest), ok=False)
        self.assertIn("does not parse", r.stderr)
        self.assertEqual((self.dest / "scripts/session.sh").read_text(), FILES["scripts/session.sh"])
        self.change("scripts/session.sh", "#!/bin/sh\n: fixed\n")
        self.sync("--repair-login", str(self.dest))
        self.assertEqual((self.dest / "scripts/session.sh").read_text(), "#!/bin/sh\n: fixed\n")
        self.assertFalse(self.log.exists())
        self.assertNotEqual(self.sync("--repair-login", ok=False).returncode, 0)        # it needs the path

    def test_auto_destination_uses_the_display_and_refuses_two(self):
        other = Path(self.tmp.name) / "shell with spaces"
        shutil.copytree(self.dest, other)
        block = "Instance {n}:\n  Config path: {p}/shell.qml\n  Display connection: wayland/{d}\n"
        self.list.write_text(block.format(n=1, p=self.dest, d="wayland-1") + block.format(n=2, p=other, d="wayland-9"))
        self.env["WAYLAND_DISPLAY"] = "wayland-9"
        self.assertIn("0 files to update in " + str(other), self.sync("--check").stdout)
        self.env["WAYLAND_DISPLAY"] = ""
        self.assertIn("Found 2 running ZORIA checkouts", self.sync("--list", ok=False).stderr)

    def test_desktop_update_reloads_and_waits_for_the_shell(self):
        self.change("modules/desktop/Desk.qml", "Item { id: desk }\n")
        r = self.sync(str(self.dest), "--desktop-update")
        self.assertIn("Reloaded " + str(self.dest) + " on wayfire", r.stdout)
        calls = self.log.read_text()
        self.assertIn("ipc call action inspect", calls)
        self.assertIn("ipc call action run ui:reload", calls)
        self.assertEqual((self.dest / "modules/desktop/Desk.qml").read_text(), "Item { id: desk }\n")

    def test_read_only_settings_after_the_reload_are_said(self):
        self.state.write_text(json.dumps({"backend": "wayfire", "loadedAt": 1, "settingsReady": True, "settingsError": "disk full"}))
        r = self.sync(str(self.dest), "--desktop-update", ok=False)
        self.assertIn("read-only settings. disk full", r.stderr)

    def test_an_unsupported_session_copies_nothing(self):
        self.state.write_text(json.dumps({"backend": "labwc", "loadedAt": 1, "settingsReady": True}))
        self.change("modules/bar/Bar.qml", "Item { id: x }\n")
        r = self.sync(str(self.dest), ok=False)
        self.assertIn("Unsupported session: labwc", r.stderr)
        self.assertEqual((self.dest / "modules/bar/Bar.qml").read_text(), "Item {}\n")

    def test_scoped_syncs_take_no_fonts_and_sonar_needs_fs(self):
        self.assertEqual(self.sync(str(self.dest), "--fs-only", "--sddm", ok=False).returncode, 2)
        self.assertEqual(self.sync(str(self.dest), "--sonar", ok=False).returncode, 2)

    def test_the_script_runs_the_helper(self):
        text = (ROOT / "scripts/sync-live.sh").read_text()
        self.assertIn('exec "$root/bin/zoria-helper" sync-live "$@"', text)
        self.assertTrue((ROOT / "scripts/sync-live.sh").stat().st_mode & stat.S_IXUSR)


if __name__ == "__main__":
    unittest.main()
