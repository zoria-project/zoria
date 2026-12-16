"""The plugin packages (bin/revish-helper plugins, tools/helper/plugins.cpp): installing never runs a plugin's code."""
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def helper(*args):
    return subprocess.run([str(ROOT / "bin/revish-helper"), "plugins", *map(str, args)], capture_output=True, text=True)


class PluginTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True)

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.source = self.base / "source"
        self.source.mkdir()
        self.root = self.base / "installed"
        self.manifest = dict(id="test.fixture", name="Fixture", version="1.0", apiVersion=1,
                             author="Test", license="MIT", description="Test fixture", entry="Main.qml")
        self.write_manifest()
        (self.source / "Main.qml").write_text("import QtQuick\nQtObject {}\n")

    def write_manifest(self):
        (self.source / "plugin.json").write_text(json.dumps(self.manifest))

    def install(self):
        return helper("--root", self.root, "install", self.source)

    def listed(self):
        return json.loads(helper("--root", self.root, "list").stdout)

    def test_install_and_discover(self):
        self.assertEqual(self.install().returncode, 0)
        items = self.listed()
        self.assertEqual(len(items), 1)
        self.assertTrue(items[0]["valid"])
        self.assertEqual(items[0]["id"], "test.fixture")
        self.assertTrue((self.root / "test.fixture/Main.qml").exists())
        self.assertFalse([p for p in self.root.iterdir() if p.name.startswith(".install-")])    # no staging left

    def test_existing_package_is_not_overwritten(self):
        self.install()
        self.assertNotEqual(self.install().returncode, 0)

    def test_entry_cannot_escape_package(self):
        self.manifest["entry"] = "../outside.qml"
        self.write_manifest()
        (self.base / "outside.qml").write_text("import QtQuick\nQtObject {}")
        self.assertNotEqual(helper("check", self.source).returncode, 0)

    def test_symlink_rejected(self):
        (self.source / "alias.qml").symlink_to(self.source / "Main.qml")
        self.assertNotEqual(helper("check", self.source).returncode, 0)

    def test_version_and_metadata_validated(self):
        for key, value in (("apiVersion", 2), ("apiVersion", True), ("id", "../escape"), ("author", "")):
            with self.subTest(key=key, value=value):
                previous = self.manifest[key]
                self.manifest[key] = value
                self.write_manifest()
                self.assertNotEqual(helper("check", self.source).returncode, 0)
                self.manifest[key] = previous

    def test_bad_package_does_not_hide_valid_packages(self):
        self.install()
        bad = self.root / "broken"
        bad.mkdir()
        (bad / "plugin.json").write_text("not JSON")
        items = self.listed()
        self.assertEqual(len(items), 2)
        self.assertEqual(sum(i["valid"] for i in items), 1)

    def export(self):
        self.bundle = self.base / "plugin backup"
        self.assertEqual(self.install().returncode, 0)
        result = helper("--root", self.root, "export", self.bundle)
        self.assertEqual(result.returncode, 0, result.stderr)
        return self.bundle / "packages" / self.manifest["id"]

    def test_portable_offline_registry(self):
        import hashlib
        asset = self.source / "assets" / ".binary data"
        asset.parent.mkdir()
        asset.write_bytes(bytes(range(256)))
        self.export()
        lock = (self.bundle / "plugins.lock.json").read_text()
        self.assertNotIn(str(self.base), lock)
        record = json.loads(lock)["plugins"][0]
        self.assertEqual(record["version"], "1.0")
        self.assertEqual(record["sha256"]["assets/.binary data"], hashlib.sha256(asset.read_bytes()).hexdigest())
        self.root.rename(self.base / "old")
        self.bundle = self.bundle.rename(self.base / "moved")
        self.assertEqual(helper("verify", self.bundle).returncode, 0)
        for expected in ["Restored 1", "Restored 0"]:
            r = helper("--root", self.root, "restore", self.bundle)
            self.assertIn(expected, r.stdout, r.stderr)
        self.assertEqual((self.root / "test.fixture/assets/.binary data").read_bytes(), asset.read_bytes())
        self.assertNotEqual(helper("--root", self.root, "export", self.bundle).returncode, 0)

    def test_reject_modified_packages_and_lock(self):
        package = self.export()
        target = self.base / "target"
        for path in [package / "Main.qml", package / "extra.qml", self.bundle / "plugins.lock.json"]:
            old = path.read_bytes() if path.exists() else None
            path.write_text("changed")
            self.assertNotEqual(helper("verify", self.bundle).returncode, 0)
            self.assertNotEqual(helper("--root", target, "restore", self.bundle).returncode, 0)
            self.assertEqual(list(target.iterdir()), [])
            path.write_bytes(old) if old else path.unlink()
        (package / "Main.qml").unlink()
        (package / "Main.qml").symlink_to(self.source / "Main.qml")
        self.assertNotEqual(helper("--root", target, "restore", self.bundle).returncode, 0)

    def test_conflict_prevents_partial_restore(self):
        self.install()
        self.manifest["id"] = "another"
        self.write_manifest()
        self.export()
        target = self.base / "target"
        self.manifest["id"] = "test.fixture"
        self.write_manifest()
        (self.source / "Main.qml").write_text("local edits")
        self.assertEqual(helper("--root", target, "install", self.source).returncode, 0)
        r = helper("--root", target, "restore", self.bundle)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("test.fixture", r.stderr)
        self.assertFalse((target / "another").exists())
        self.assertEqual((target / "test.fixture/Main.qml").read_text(), "local edits")

    def test_fish_without_mount(self):
        import os
        import shutil
        if not shutil.which("fish"):
            self.skipTest("needs fish")
        env = dict(os.environ, HOME=str(self.base), XDG_DATA_HOME=str(self.base), ZORIA_FS=str(self.base/"absent"))
        self.root = self.base / "revish/plugins"
        self.install()
        for args in [["list"], ["export", "portable backup"], ["verify", "portable backup"], ["restore", "portable backup"]]:
            r = subprocess.run(["fish", ROOT/"scripts/zoria.fish", "plugins", *args], env=env, cwd=self.base,
                               capture_output=True, text=True, timeout=5)
            self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse((self.base / "absent").exists())

    def test_remove(self):
        self.install()
        self.assertEqual(helper("--root", self.root, "remove", "test.fixture").returncode, 0)
        self.assertEqual(self.listed(), [])
        self.assertNotEqual(helper("--root", self.root, "remove", "../x").returncode, 0)


if __name__ == "__main__":
    unittest.main()
