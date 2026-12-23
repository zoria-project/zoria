"""Every use of a service or of the settings in the shell's QML names something that is there. A name that is not there is
undefined, or a call that fails, and only when that line runs: a button that does nothing (Scan.toggle, Nox.useServer), a
colour that is black (Theme.danger)."""
import re
import unittest

from test_qml_rules import ROOT, blanked

KIND = r"(?:list<[\w.]+>|[\w.]+)"


def singletons():
    """{name: what it has}: its own properties, functions and signals, with their change signals and handlers"""
    out = {}
    for d in ("services", "config"):
        for p in (ROOT / d).glob("*.qml"):
            t = blanked(p.read_text())
            if "pragma Singleton" not in t:
                continue
            own = r"(?:^    |;\s*)(?:(?:readonly|required|default) )*"
            names = set(re.findall(own + r"property\s+(?:alias|" + KIND + r")\s+(\w+)", t, re.M)) | set(re.findall(r"^    (?:function|signal)\s+(\w+)", t, re.M))
            out[p.stem] = names | {n + "Changed" for n in names} | {"objectName", "destroy", "toString"}
    return out


class Members(unittest.TestCase):
    def test_what_is_asked_of_a_service_is_there(self):
        have, bad = singletons(), []
        self.assertGreater(len(have), 60)
        self.assertIn("setConfig", have["Settings"])
        for d in ("services", "config", "components", "modules", "."):
            for p in (ROOT.glob("*.qml") if d == "." else (ROOT / d).rglob("*.qml")):
                t = blanked(p.read_text())
                for m in re.finditer(r"(?<![\w.$])([A-Z]\w+)\.([a-z]\w*)", t):
                    if m[1] in have and m[1] != p.stem and m[2] not in have[m[1]]:
                        bad.append(f"{p.relative_to(ROOT)}:{t.count(chr(10), 0, m.start()) + 1} {m[0]}")
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()
