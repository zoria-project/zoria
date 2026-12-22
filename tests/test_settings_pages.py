"""The settings window's pages (modules/settings/settingsPages.js, ROADMAP 217): every setting is on one page that the
sidebar lists, and a page's sections name only settings that are shown there."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
JS = (ROOT / "modules/settings/settingsPages.js").read_text()


def block(name):
    return re.search(rf"^var {name} = (\{{|\[)\n(.*?)^(\}}|\])", JS, re.S | re.M)[2]


def settings():
    found = {}
    for m in re.finditer(r'\{[^{}\n]*?\bgroup: "([A-Z ]+)"[^\n]*?\bkey: "(\w+)"', (ROOT / "services/Settings.qml").read_text()):
        found[m[2]] = m[1]
    helper = (ROOT / "tools/helper/settings.cpp").read_text()
    for m in re.finditer(r'(?:\{|field\()"(\w+)", "([A-Z]+)", "', helper):
        found[m[1]] = m[2]
    return found


class SettingsPages(unittest.TestCase):
    def setUp(self):
        self.sidebar = [g for part in re.findall(r"groups: \[(.*?)\]", block("categories"), re.S) for g in re.findall(r'"([A-Z ]+)"', part)]
        self.homes = dict(re.findall(r'"([A-Z ]+)": "([A-Z ]+)"', block("homes")))
        self.moved = dict(re.findall(r'(\w+): "([A-Z ]+)"', block("moved")))
        self.keys = settings()

    def page(self, key):
        return self.moved.get(key) or self.homes.get(self.keys[key], self.keys[key])

    def test_every_setting_is_on_a_page_of_the_sidebar(self):
        self.assertGreater(len(self.keys), 300)
        self.assertEqual(len(self.sidebar), len(set(self.sidebar)))
        self.assertEqual([k for k in self.keys if self.page(k) not in self.sidebar], [])
        self.assertEqual([k for k in self.moved if k not in self.keys], [])

    def test_the_old_names_open_a_page(self):
        for old in ("BEHAVIOUR", "PATHS", "SESSION", "TYPE", "THEMES", "ALERTS", "LANGUAGE", "PLUGINS"):
            self.assertIn(self.homes[old], self.sidebar, old)
            self.assertNotIn(old, self.sidebar)

    def test_sections_name_what_the_page_shows(self):
        entries = re.split(r'^    "([A-Z ]+)": \{ title:', block("pages"), flags=re.M)[1:]
        self.assertEqual(sorted(entries[::2]), sorted(self.sidebar))
        for page, text in zip(entries[::2], entries[1::2]):
            listed = [k for part in re.findall(r"(?:keys|more): \[(.*?)\]", text, re.S) for k in re.findall(r'"(\w+)"', part)]
            self.assertEqual(len(listed), len(set(listed)), page)
            self.assertEqual([k for k in listed if k not in self.keys or self.page(k) != page], [], page)


if __name__ == "__main__":
    unittest.main()
