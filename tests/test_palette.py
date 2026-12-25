"""A whole palette out of a few colours (services/palette.js), run by node as it stands in the file: whatever a model
thinks of can be read, what is no colour is refused, and a colour that was good is left as it was given."""
import json
import random
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "services/palette.js").read_text().replace(".pragma library", "")


@unittest.skipUnless(shutil.which("node"), "node is not here")
class Palette(unittest.TestCase):
    def node(self, script):
        return json.loads(subprocess.run(["node", "-e", SOURCE + script], capture_output=True, text=True, check=True, timeout=30).stdout)

    def test_anything_can_be_read(self):
        r = random.Random(7)
        some = lambda: "#%06x" % r.randrange(1 << 24)
        given = [{"bg": some(), "fg": some(), "accent": some(), "critical": some(), "amber": some()} for _ in range(400)]
        given += [{"bg": "#808080", "fg": "#808080", "accent": "#808080"}, {"bg": "#000", "fg": "#000", "accent": "#000"}, {"bg": "#fff", "fg": "#fff", "accent": "#fff"}]
        worst = self.node(f"""const w = {{}}
            for (const g of {json.dumps(given)}) {{
                const c = compose(g).colors
                if (KEYS.some(k => !/^#[0-9a-f]{{6}}$/.test(c[k]))) throw "no colour in " + JSON.stringify(c)
                const see = (k, a, b) => w[k] = Math.min(w[k] || 99, contrast(c[a], c[b]))
                see("text", "fg", "bg"); see("dim", "fgDim", "bg"); see("faint", "fgFaint", "bg"); see("picked", "onAccent", "accent")
                see("accent", "accent", "bg"); see("error", "critical", "bg"); see("warning", "amber", "bg")
            }}
            console.log(JSON.stringify(w))""")
        # the middle greys are the hard case: nothing stands out more on them than black or white does
        for k, least in {"text": 4.5, "dim": 4, "faint": 3, "picked": 4.5, "accent": 3, "error": 4, "warning": 4}.items():
            self.assertGreaterEqual(worst[k], least, (k, worst))

    def test_a_good_one_is_left_alone(self):
        got = self.node("""console.log(JSON.stringify([compose({bg: "#120a1c", fg: "#ece4f7", accent: "#b388ff", critical: "#ff6b81", amber: "#f2c66d"}),
            compose({bg: "#120a1c", fg: "#40304f", accent: "#b388ff"})]))""")
        self.assertEqual({k: got[0]["colors"][k] for k in ("bg", "fg", "accent", "critical", "amber")},
                         {"bg": "#120a1c", "fg": "#ece4f7", "accent": "#b388ff", "critical": "#ff6b81", "amber": "#f2c66d"})
        self.assertEqual((got[0]["moved"], got[1]["moved"]), ([], ["text"]))

    def test_what_is_no_palette(self):
        words = ["VIOLET HOUR bg=#120a1c fg=#ece4f7 accent=#b388ff", "ŻÓŁĆ 2 bg=#111 fg=#eee accent=#fd0", "X", "X bg=red fg=#fff accent=#fff", "X bg=#111 fg=#eee",
                 "a,b bg=#111 fg=#eee accent=#fd0", "X bg=#111 fg=#eee accent=#fd0 run=#123456", " bg=#111 fg=#eee accent=#fd0", "N" * 25 + " bg=#111 fg=#eee accent=#fd0"]
        got = self.node(f"console.log(JSON.stringify({json.dumps(words)}.map(w => {{ const p = parse(w); return !p ? 'none' : compose(p.given) ? p.name : 'short' }})))")
        self.assertEqual(got, ["VIOLET HOUR", "ŻÓŁĆ 2", "none", "none", "short", "none", "none", "none", "none"])


if __name__ == "__main__":
    unittest.main()
