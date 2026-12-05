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

    def test_remove(self):
        self.install()
        self.assertEqual(helper("--root", self.root, "remove", "test.fixture").returncode, 0)
        self.assertEqual(self.listed(), [])
        self.assertNotEqual(helper("--root", self.root, "remove", "../x").returncode, 0)


if __name__ == "__main__":
    unittest.main()
