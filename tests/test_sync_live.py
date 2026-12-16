"""Simulate a running shell. No IPC calls or writes to the desktop."""
import importlib.util
from contextlib import redirect_stdout
from io import StringIO
import json
import os
import subprocess
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("sync_live", ROOT / "scripts/sync-live.py")
sync = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sync)


class Sync(unittest.TestCase):
    def test_weles_launcher_icons(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {"XDG_DATA_HOME": tmp}):
            apps = Path(tmp) / "applications"
            apps.mkdir()
            gui = apps / "revish-weles.desktop"
            tui = apps / "zaiac-tui-123.desktop"
            other = apps / "zaiac-tui-other.desktop"
            old = "[Desktop Entry]\nIcon=accessories-text-editor\n"
            gui.write_text(old + f"Exec=sh {ROOT}/scripts/app.sh weles %F\nComment=local\n")
            tui.write_text(old + 'X-Zaiac-TUI=true\nName=Weles TUI\n'
                           f'Exec="alacritty" "-e" "{ROOT}/bin/revish-weles" "--tui"\n')
            other.write_text(tui.read_text().replace(str(ROOT), "/elsewhere"))
            sync.sync_weles_icons(ROOT)
            self.assertIn("Icon=revish-weles", gui.read_text())
            self.assertIn("Comment=local", gui.read_text())
            self.assertIn("Icon=revish-weles", tui.read_text())
            self.assertIn(old, other.read_text())
            icons = Path(tmp) / "icons/hicolor"
            self.assertTrue((icons / "scalable/apps/revish-weles.svg").is_file())
            self.assertTrue((icons / "32x32/apps/revish-weles.png").is_file())
            svg = icons / "scalable/apps/revish-weles.svg"
            png = icons / "32x32/apps/revish-weles.png"
            svg.write_bytes((ROOT / "docs/weles/07-weles.svg").read_bytes())
            png.write_bytes((ROOT / "docs/weles/mini/07-weles.png").read_bytes())
            sync.sync_weles_icons(ROOT)
            self.assertEqual(svg.read_bytes(), (ROOT / "assets/app-icons/revish-weles.svg").read_bytes())
            self.assertEqual(png.read_bytes(), (ROOT / "assets/app-icons/revish-weles-32.png").read_bytes())
            svg.write_text("custom artwork")
            sync.sync_weles_icons(ROOT)
            self.assertEqual(svg.read_text(), "custom artwork")
            gui.write_text(gui.read_text().replace("Icon=revish-weles", "Icon=custom"))
            tui.rename(apps / "linked")
            tui.symlink_to(apps / "linked")
            tui.write_text(tui.read_text().replace("Icon=revish-weles", "Icon=accessories-text-editor"))
            sync.sync_weles_icons(ROOT)
            self.assertIn("Icon=custom", gui.read_text())
            self.assertIn(old, tui.read_text())

    def test_min_command_preserves_existing_entries(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {"HOME": tmp}):
            dest = Path(tmp) / "my checkout"
            editor = dest / "bin/revish-weles"
            editor.parent.mkdir(parents=True)
            editor.write_text("#!/bin/sh\necho ok")
            editor.chmod(0o755)
            link = Path(tmp) / ".local/bin/min"
            link.parent.mkdir(parents=True)
            link.symlink_to(dest / "bin/revish-min")           # MIN's own link moves over to Weles
            sync.sync_min_command(dest)
            sync.sync_min_command(dest)
            self.assertEqual(link.resolve(), editor)
            self.assertEqual((Path(tmp) / ".local/bin/weles").resolve(), editor)
            self.assertEqual(subprocess.check_output([link]).strip(), b"ok")
            link.unlink()
            link.write_text("custom")
            with redirect_stdout(StringIO()):
                sync.sync_min_command(dest)
                self.assertEqual(link.read_text(), "custom")
                link.unlink()
                link.symlink_to("missing")
                sync.sync_min_command(dest)
                self.assertEqual(link.readlink(), Path("missing"))

    def test_min_entry_preserves_edits_and_other_checkouts(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {"XDG_DATA_HOME": tmp}):
            apps = Path(tmp) / "applications"
            apps.mkdir()
            index = apps / "revish-files.desktop"
            entry = apps / "revish-weles.desktop"
            old = apps / "revish-min.desktop"
            index.write_text("Exec=sh /elsewhere/scripts/app.sh files %u")
            sync.sync_min_entry(ROOT)
            self.assertFalse(entry.exists())
            index.write_text(f"Exec=sh {ROOT}/scripts/app.sh files %u")
            sync.sync_min_entry(ROOT)
            self.assertIn(f"Exec=sh {ROOT}/scripts/app.sh weles %F", entry.read_text())
            entry.write_text("local edits")
            sync.sync_min_entry(ROOT)
            self.assertEqual(entry.read_text(), "local edits")
            # MIN's entry for this checkout makes way for Weles's; one for another checkout stays
            entry.unlink()
            old.write_text(f"[Desktop Entry]\nExec=sh {ROOT}/scripts/app.sh min %F\n")
            sync.sync_min_entry(ROOT)
            self.assertFalse(old.exists())
            self.assertIn("Name=Weles", entry.read_text())
            old.write_text("[Desktop Entry]\nExec=sh /elsewhere/scripts/app.sh min %F\n")
            sync.sync_min_entry(ROOT)
            self.assertTrue(old.exists())

    def test_retired_effects_preserve_user_changes(self):
        import hashlib
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp).resolve()
            original, edited, link = (dest / f for f in ("stock.wav", "edited.wav", "link.wav"))
            original.write_bytes(b"stock")
            edited.write_bytes(b"custom")
            link.symlink_to(original)
            hashes = {p.name: hashlib.sha256(b"stock").hexdigest() for p in (link, original, edited)}
            with patch.object(sync, "RETIRED_SFX", hashes):
                sync.sync_files(dest, ["shell.qml", "services/Notifs.qml"], [], dest, {}, False)
            self.assertFalse(original.exists())
            self.assertEqual(edited.read_bytes(), b"custom")
            self.assertTrue(link.is_symlink())

    def test_auto_destination_uses_display_and_rejects_ambiguity(self):
        with tempfile.TemporaryDirectory() as tmp:
            def instance(name, display):
                path = Path(tmp, name)
                for f in ("scripts/session-common.sh", "presets/index.json", "shell.qml"):
                    (path / f).parent.mkdir(parents=True, exist_ok=True)
                    (path / f).touch()
                return f"Instance {name}:\n  Config path: {path}/shell.qml\n  Display connection: wayland/{display}\n"
            listing = instance("shell with spaces", "wayland-1") + instance("another", "wayland-2")
            with patch.dict(sync.os.environ, WAYLAND_DISPLAY="wayland-1"):
                with patch.object(sync, "read", return_value=listing):
                    self.assertEqual(sync.running_checkout(), Path(tmp, "shell with spaces"))
                with patch.object(sync, "read", return_value=listing + instance("other", "wayland-1")):
                    with self.assertRaisesRegex(SystemExit, "Found 2"):
                        sync.running_checkout()

    def test_list_never_writes_or_contacts_ipc(self):
        buf = StringIO()
        with patch.object(sync.sys, "argv", ["sync-live.py", "--list", "/tmp/example"]), \
                patch.object(sync, "plan", return_value=["shell.qml"]), patch.object(sync, "fish_copies", return_value={}), \
                patch.object(sync, "read") as read, patch.object(sync, "copy") as copy, redirect_stdout(buf):
            sync.main()
        self.assertIn("shell.qml", buf.getvalue())
        self.assertNotIn("\x1b", buf.getvalue())
        read.assert_not_called()
        copy.assert_not_called()

    def test_fish_only_keeps_unrelated_files_and_user_edits(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp)
            (dest / "shell.qml").touch()
            (dest / "install.sh").write_text("local edits")
            config = dest / "config"
            old = b"old integration"
            for name in sync.FISH:
                (dest / name).parent.mkdir(parents=True, exist_ok=True)
                (dest / name).write_bytes(old)
            target = config / "fish/conf.d/zoria.fish"
            target.parent.mkdir(parents=True)
            target.write_bytes(b"custom fish")
            with patch.dict(sync.os.environ, REVISH_BASE_CONFIG_HOME=str(config)), \
                    patch.object(sync.sys, "argv", ["sync-live.py", "--fish-only", tmp]), \
                    patch.object(sync, "read", return_value=""), \
                    patch.object(sync.subprocess, "check_output", return_value=old), \
                    patch.object(sync.subprocess, "run") as run:
                with self.assertRaisesRegex(SystemExit, "Local changes"):
                    sync.main()
                self.assertEqual((dest / sync.FISH[0]).read_bytes(), old)
                target.write_bytes(old)
                sync.main()
                sync.main()
                run.assert_not_called()
            self.assertEqual(target.read_bytes(), (ROOT / sync.FISH[1]).read_bytes())
            self.assertEqual((dest / "install.sh").read_text(), "local edits")

    def test_fs_only_builds_before_copy_and_leaves_installer_alone(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp)
            source = dest / "src"
            for name in sync.FS_FILES + sync.SONAR + ["bin/zoriafs"]:
                for base in (source, dest):
                    (base / name).parent.mkdir(parents=True, exist_ok=True)
                (source / name).write_bytes(b"new")
            (dest / "shell.qml").touch()
            (dest / "install.sh").write_bytes(b"user")
            with patch.object(sync, "ROOT", source), patch.object(sync, "read", return_value=""), \
                    patch.object(sync.sys, "argv", ["sync-live.py", "--fs-only", "--sonar", tmp]), \
                    patch.dict(sync.os.environ, REVISH_BASE_CONFIG_HOME=tmp), \
                    patch.object(sync.subprocess, "run") as run, redirect_stdout(StringIO()):
                run.side_effect = OSError("failed build")
                with self.assertRaisesRegex(OSError, "failed build"):
                    sync.main()
                self.assertFalse((dest / sync.FS_FILES[0]).exists())
                run.side_effect = None
                run.reset_mock()
                sync.main()
                run.assert_called_once_with(["sh", source / "scripts/build-fs.sh", "--if-stale"], check=True)
                for name in sync.FS_FILES + sync.SONAR + ["bin/zoriafs"]:
                    self.assertEqual((dest / name).read_bytes(), b"new")
                self.assertEqual((dest / "install.sh").read_bytes(), b"user")

    def test_silent_types_repair_without_ipc(self):
        import shutil
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp)
            for folder in ("services", "components", "config"):
                shutil.copytree(ROOT / folder, dest / folder)
            for name in sync.COMPAT_QML:
                (dest / name).unlink()
                self.assertIn(name, sync.DESKTOP_UPDATE)
                self.assertNotIn(name, sync.RETIRED_SFX)
            entry = dest / "shell.qml"
            entry.write_text("""import QtQuick
import Quickshell
import qs.services
import qs.components
import qs.services.sound
ShellRoot {
    TypingSounds {}
    SoundBank {}
    Timer {
        interval: 100; running: true
        onTriggered: {
            console.log("silent-repair", Sounds.bankState, Sounds.play("enter"))
            Qt.quit()
        }
    }
}
""")
            def git(*args):
                self.assertEqual(args[0], "git")
                return "".join(" D " + f + "\0" for f in sync.COMPAT_QML) if "status" in args else "same"
            with patch.object(sync.sys, "argv", ["sync-live.py", "--repair-qml", tmp]), \
                    patch.object(sync, "read", side_effect=git), patch.object(sync, "fish_copies") as fish:
                sync.main()
                sync.main()
                fish.assert_not_called()
                for name in sync.COMPAT_QML:
                    self.assertEqual((dest / name).read_bytes(), (ROOT / name).read_bytes())
                if shutil.which("qs"):
                    result = subprocess.run(["qs", "--no-color", "-p", tmp], timeout=12,
                        env=dict(HOME=tmp, PATH="/usr/bin:/bin", XDG_RUNTIME_DIR=tmp, REVISH_TEST="1",
                                 QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software"),
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                    self.assertIn("silent-repair none false", result.stdout, result.stdout[-1500:])
                (dest / "services/Sounds.qml").write_text("local edits")
                with self.assertRaisesRegex(SystemExit, "Local changes"):
                    sync.main()

    def test_login_repair_offline(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp)
            (dest / "shell.qml").touch()
            (dest / "scripts").mkdir()
            (dest / "bin").mkdir()
            helper = dest / "bin/revish-helper"
            helper.write_text('#!/bin/sh\necho "$@" > "$HOME/adapter"\n')
            helper.chmod(0o755)
            for name in sync.LOGIN_FILES:
                (dest / name).write_text("old")
            (dest / "scripts/qt-theme.sh").write_text("echo kde")
            (dest / "scripts/build-wayfire-deco.sh").write_text("exit 0")
            (dest / "scripts/build-helper.sh").write_text('touch "$HOME/unwanted-build"')
            wayfire = dest / "bin/wayfire"
            wayfire.write_text('#!/bin/sh\necho "$@" > "$HOME/compositor"\n')
            wayfire.chmod(0o755)
            with patch.object(sync.sys, "argv", ["sync-live.py", "--repair-login", tmp]), \
                    patch.object(sync, "read", return_value=""), patch.object(sync, "fish_copies") as fish:
                sync.main()
                sync.main()
                fish.assert_not_called()
            for name in sync.LOGIN_FILES:
                self.assertEqual((dest / name).read_bytes(), (ROOT / name).read_bytes())
            subprocess.run([dest / sync.LOGIN_FILES[0], "wayfire"], check=True,
                           env=dict(HOME=tmp, PATH=f"{dest}/bin:/usr/bin:/bin"))
            self.assertFalse((dest / "unwanted-build").exists())
            self.assertEqual((dest / "adapter").read_text().strip(), "apply wayfire standard")
            self.assertEqual((dest / "compositor").read_text().strip(), f"-c {dest}/.config/revish/wayfire.ini")

    def test_synced_cpp_does_not_trigger_rebuild(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "main.cpp"
            src.write_text("test")
            os.utime(src, (100, 100))
            target = Path(tmp) / "copy.cpp"
            sync.copy(src, target)
            self.assertEqual(target.stat().st_mtime_ns, src.stat().st_mtime_ns)

    def test_terminal_display_and_plain_mode(self):
        with patch.object(sync.sys.stdout, "isatty", return_value=True), \
                patch.dict(sync.os.environ, TERM="xterm", NO_COLOR=""):
            self.assertIn("\x1b", sync.Display().paint("32", "ready"))
            self.assertFalse(sync.Display(plain=True).tty)
            with patch.dict(sync.os.environ, NO_COLOR="1"):
                self.assertEqual(sync.Display().paint("32", "ready"), "ready")

    def test_preset_fonts_are_selective(self):
        for preset in ["ATTACHE", "BENTO", "WONDERLAND", "RED COURT", "STANDARD"]:
            state = {"config.presetName": preset, "theme.bg": "blue", "config.desktopHare": True}

            def read(action, key, *args):
                if action == "get":
                    return json.dumps(state[key])
                self.assertEqual(action, "setting")
                self.assertTrue(key.startswith("theme.font") or key == "theme.terminalFont")
                state[key] = json.loads(args[0])
                return "true"

            with patch.object(sync, "read", read):
                sync.preset_fonts([])
            if preset == "STANDARD":
                self.assertNotIn("theme.font", state)
            elif preset in ("ATTACHE", "BENTO"):
                self.assertEqual(state["theme.font"], "BlexMono Nerd Font")
            else:
                self.assertEqual(state["theme.fontDisplay"], "Cormorant SC")
            self.assertEqual(state["theme.bg"], "blue")
            self.assertTrue(state["config.desktopHare"])

    def test_copy_and_refuse_edits(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp).resolve()
            (dest / "shell.qml").write_text("old")
            with patch.object(sync, "read", return_value=""):
                changes = sync.plan(dest)
                self.assertEqual(changes, sync.FILES)
                for name in changes:
                    (dest / name).parent.mkdir(parents=True, exist_ok=True)
                    sync.copy(ROOT / name, dest / name)
                self.assertEqual(sync.plan(dest), [])
            (dest / "services/Settings.qml").write_text("other edits")
            with patch.object(sync, "read", return_value=" M services/Settings.qml\0"):
                with self.assertRaisesRegex(SystemExit, "Local changes"):
                    sync.plan(dest)
            self.assertEqual((dest / "services/Settings.qml").read_text(), "other edits")


if __name__ == "__main__":
    unittest.main()
