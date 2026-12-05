"""Rules for the shell's QML that nothing else would catch until the shell runs."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKIP = {".work", "generated_images", ".git"}


def qml_files():
    for p in ROOT.rglob("*.qml"):
        if not SKIP & set(p.relative_to(ROOT).parts):
            yield p


def ipc_blocks(text):
    """The body of each IpcHandler { ... }, by counting braces."""
    for m in re.finditer(r"\bIpcHandler\s*\{", text):
        depth, i = 1, m.end()
        while depth and i < len(text):
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        yield text[m.end():i]


class Singletons(unittest.TestCase):
    def test_no_curly_brace_above_the_pragma(self):
        # Quickshell stops looking for "pragma Singleton" at the first "{", even inside a comment; the file is then a plain
        # type, and every Foo.bar() elsewhere fails at run time ("Property 'bar' of object Foo is not a function").
        # services/Journal.qml was caught this way (2026-12-05).
        bad = []
        for p in qml_files():
            lines = p.read_text(errors="replace").splitlines()
            n = next((i for i, l in enumerate(lines) if re.match(r"\s*pragma\s+Singleton\b", l)), None)
            if n is not None and any("{" in l for l in lines[:n]):
                bad.append(str(p.relative_to(ROOT)))
        self.assertEqual(bad, [])


class Ipc(unittest.TestCase):
    def test_functions_the_command_line_can_call(self):
        # "qs ipc call <target> show ..." is read as "qs ipc show", and a parameter named "date" (a QML type) keeps the
        # function from being registered at all; both were caught by tests/strata_panel.py (2026-12-05).
        bad = []
        for p in qml_files():
            text = p.read_text(errors="replace")
            for block in ipc_blocks(text):
                for name, params in re.findall(r"function\s+(\w+)\s*\(([^)]*)\)", block):
                    if name in ("show", "call", "prop"):
                        bad.append(f"{p.relative_to(ROOT)}: {name}()")
                    if re.search(r"\bdate\s*:", params):
                        bad.append(f"{p.relative_to(ROOT)}: {name}(date: ...)")
        self.assertEqual(bad, [])


class StartsWithTheShell(unittest.TestCase):
    def test_services_that_keep_things_run_from_the_start(self):
        # a singleton is made on first use; these must keep things from the start, not from the first look at their panel
        # (the clipboard history missed copies, STRATA missed the day; caught by tests/locket_panel.py, 2026-12-05)
        shell = (ROOT / "shell.qml").read_text()
        for name in ("Sounds", "NetMon", "Clipboard", "Journal"):
            self.assertRegex(shell, rf"readonly property var \w+: {name}\b")


if __name__ == "__main__":
    unittest.main()
