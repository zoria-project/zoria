"""Exercise the actual QML JavaScript in Qt's JS engine, without a compositor."""
from pathlib import Path
import json
import unittest
from PySide6.QtCore import QCoreApplication
from PySide6.QtQml import QJSEngine


class TaskSearchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QCoreApplication.instance() or QCoreApplication([])

    def setUp(self):
        self.engine = QJSEngine()
        script = Path(__file__).resolve().parents[1] / "components/taskSearch.js"
        result = self.engine.evaluate(script.read_text())
        self.assertFalse(result.isError())

    def search(self, buffer, ch, names, selected=0):
        args = ",".join(json.dumps(v) for v in (buffer, ch, names, selected))
        return self.engine.evaluate(f"advance({args})").toVariant()

    def test_multiple_letters_narrow_query(self):
        names = ["Files", "Firefox", "Editor"]
        match = self.search("", "f", names)
        for ch in "ire":
            match = self.search(match["buffer"], ch, names, match["index"])
        self.assertEqual(match, {"buffer": "fire", "index": 1})

    def test_repeated_letter_cycles_duplicates(self):
        names = ["Alacritty one", "Firefox", "Alacritty two"]
        self.assertEqual(self.search("a", "a", names)["index"], 2)
        self.assertEqual(self.search("aa", "a", names, 2)["index"], 0)

    def test_no_match_and_empty_list_keep_selection(self):
        self.assertEqual(self.search("", "z", ["Firefox", "Files"], 1)["index"], 1)
        self.assertEqual(self.search("", "z", [])["index"], 0)

    def test_name_can_be_extended_after_cycling(self):
        names = ["Alacritty", "Archive"]
        match = self.search("a", "a", names)
        match = self.search(match["buffer"], "r", names, match["index"])
        self.assertEqual(match, {"buffer": "ar", "index": 1})
