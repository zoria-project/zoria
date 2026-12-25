"""Preset families (PRESETS D26, 2026-12-03; VESPER the seventh since D38): STANDARD, PORCELAIN, CIRRUS, MAXIMALIST and SLAB WORKSPACE
(PROGMAN and its looks were taken out on 2026-12-09).
Since D33 (2026-12-04) only the six are offered; their former sub-presets (`variantOf`) are no longer listed anywhere, but
their values are kept, whole, in presets/variants, and a session on one keeps its settings. A switch writes the next
shell's settings and reloads at once (no live restyle, no fixed wait)."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADS = ["STANDARD", "VESPER", "PORCELAIN", "CIRRUS", "HALCYON", "GHOST", "REDLINE", "SACCHARIN", "SLAB WORKSPACE", "WONDERLAND", "ATTACHE"]   # ATTACHE: the last, for one kind of laptop (ROADMAP 31)
VARIANTS = {"STANDARD": ["GRAPHITE FLOW", "MIDNIGHT"], "PORCELAIN": ["POLAR LIGHT"], "CIRRUS": ["AURORA GLASS"],
            "GHOST": ["NET DIVE", "CHROME CITY", "NEON NOIR", "BLACKOUT", "TERMINAL"],
            "SLAB WORKSPACE": ["BLACK/RED", "RIO"]}

# the sub-presets offered again (PRESETS D39, the user's call: new ones, loosely after the old, two at most for each preset)
OFFERED = {"WARDEN": "STANDARD", "CARBON": "STANDARD", "LANTERN": "VESPER", "ASHEN": "VESPER", "LICHEN": "PORCELAIN",
           "RAKU": "PORCELAIN", "STARGLASS": "CIRRUS", "LAGOON": "CIRRUS",
           "ABYSSAL": "GHOST", "TUNGSTEN": "GHOST", "OXIDE": "SLAB WORKSPACE", "BRASS": "SLAB WORKSPACE",
           "TEA PARTY": "WONDERLAND", "RED COURT": "WONDERLAND",
           "BENTO": "ATTACHE", "MEMO": "ATTACHE", "KILN": "HALCYON", "VERDIGRIS": "HALCYON",
           "DAWNWATCH": "REDLINE", "MIASMA": "REDLINE"}


def contrast(a, b):
    def lum(h):
        c = [int(h.lstrip("#")[i:i + 2], 16) / 255 for i in (0, 2, 4)]
        c = [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
        return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]
    a, b = lum(a), lum(b)
    return (max(a, b) + 0.05) / (min(a, b) + 0.05)


def picture(name):
    """one named in assets/locks.json: the shell's own, or "scene:NAME", the still of a living one"""
    return ROOT / "vendor/scrim/scenes" / name[6:] / "still.png" if name.startswith("scene:") else ROOT / "assets/wallpapers" / name


def presets():
    order = json.loads((ROOT / "presets/index.json").read_text())
    return [json.loads((ROOT / f"presets/{i}.json").read_text()) for i in order]


def variants():
    return [json.loads(p.read_text()) for p in sorted((ROOT / "presets/variants").glob("*.json"))]


class OnlyOnItsMachine(unittest.TestCase):
    """ROADMAP 31: ATTACHE is offered only where the firmware says the machine is one of those laptops."""

    def test_attache_is_a_family_of_its_own_for_one_kind_of_machine(self):
        p = json.loads((ROOT / "presets/attache.json").read_text())
        self.assertEqual((p["name"], p.get("variantOf"), p["onlyOn"]), ("ATTACHE", None, "dmi:thinkpad"))
        self.assertEqual(json.loads((ROOT / "presets/index.json").read_text())[-3:], ["attache", "bento", "memo"])    # the very last, and its two
        v = p["values"]
        self.assertEqual((v["theme.radius"], v["config.surfaceStyle"]), (0, "slab"))                    # square bricks, a fine bevel
        self.assertEqual((v["theme.critical"], v["theme.amber"]), ("#d6261e", "#d6261e"))               # the one red
        self.assertGreaterEqual(contrast(v["theme.fg"], v["theme.bg"]), 7)
        self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.onAccent"]), 4.5)                   # the blue key, its white letters
        text = json.dumps(p).lower()
        for word in ("thinkpad", "lenovo", "ibm", "trackpoint"):                                          # never the maker's or the laptop's name
            self.assertNotIn(word, text.replace('"onlyon": "dmi:thinkpad"', "").replace("ibm plex mono", ""), word)

    def test_the_shell_offers_it_only_there(self):
        s = (ROOT / "services/Settings.qml").read_text()
        self.assertIn("if (root.offeredHere(p)) out.push(p)", s)
        self.assertIn('return !only.startsWith("dmi:") || machine.indexOf(only.slice(4).toLowerCase()) >= 0', s)
        self.assertIn("/sys/class/dmi/id/product_family", s)
        self.assertIn('Quickshell.env("ZORIA_DMI")', s)


class Families(unittest.TestCase):
    def test_the_six_heads_and_what_joined_them_are_offered(self):
        self.assertEqual([p["name"] for p in presets() if "variantOf" not in p], HEADS)
        for p in presets():
            self.assertEqual(p.get("variantOf"), OFFERED.get(p["name"]), p["name"])
            self.assertTrue(p.get("group"), p["name"])                      # Modern, Light, Glass, Retro, Cyberpunk, Workstation
        index = json.loads((ROOT / "presets/index.json").read_text())
        self.assertEqual(sorted(index), sorted(p.stem for p in (ROOT / "presets").glob("*.json") if p.stem != "index"))
        for head in HEADS:
            self.assertLessEqual(sum(1 for v in OFFERED.values() if v == head), 2, head)      # two at most
        old_names = {p["name"] for p in variants()}
        self.assertFalse(old_names & set(OFFERED), "the old ones stay folded; the offered ones are new")

    def test_each_sub_preset_is_its_head_in_another_light(self):
        heads = {p["name"]: p for p in presets() if "variantOf" not in p}
        frames = json.loads((ROOT / "assets/frames.json").read_text())
        for p in presets():
            if "variantOf" not in p:
                continue
            v, h = p["values"], heads[p["variantOf"]]["values"]
            # KILN is HALCYON's chrome on another desk (the user, 2026-12-10: a taskbar and a start menu, not the front
            # panel): its bar and launcher are its own
            own = {"KILN": ("config.barStyle", "config.launcherStyle")}.get(p["name"], ())
            for key in ("config.surfaceStyle", "config.barStyle", "config.launcherStyle", "config.controlStyle", "theme.font"):
                if key in h and key not in own:
                    self.assertEqual(v.get(key), h[key], p["name"] + " " + key)          # the same shell
            self.assertNotEqual(v["theme.accent"], h["theme.accent"], p["name"])
            self.assertEqual(v["config.terminalPalette"], "shell", p["name"])          # the console follows its colours
            self.assertTrue((ROOT / "assets/wallpapers" / v["config.presetWallpaper"]).is_file(), p["name"])
            key = p["name"].lower().replace(" ", "-")
            # the frame wears the accent: as its border, or (a bevelled frame, whose border is the chrome) as its title bar
            frame = frames["presets"][key]
            self.assertIn(v["theme.accent"], (frame["border.active"].lower(), frame.get("titlebar", {}).get("bg", "").lower()), p["name"])
            self.assertEqual(frames["schemes"][key]["highlight"].lower(), v["theme.accent"], p["name"])
            self.assertGreaterEqual(contrast(v["theme.fg"], v["theme.bg"]), 7, p["name"])
            self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.onAccent"]), 4.5, p["name"])

    def test_the_former_sub_presets_keep_their_values(self):
        got = {}
        for p in variants():
            self.assertIn(p["variantOf"], HEADS, p["name"])
            self.assertTrue(p["values"], p["name"])
            got.setdefault(p["variantOf"], []).append(p["name"])
        self.assertEqual({k: sorted(v) for k, v in got.items()}, {k: sorted(v) for k, v in VARIANTS.items()})

    def test_a_session_on_one_keeps_its_settings(self):
        s = (ROOT / "services/Settings.qml").read_text()
        folded = s.split("readonly property var foldedPresets: ({")[1].split("})")[0]
        for head, names in VARIANTS.items():
            for name in names:
                self.assertIn(f'"{name}": "{head}"', folded)
        body = s.split("function inferPreset() {")[1].split("\n    }")[0]
        self.assertIn("foldedPresets[former]", body)
        self.assertIn("set(named, renamed)", body)                          # the name changes, nothing is applied

    def test_gallery_shows_families(self):
        gallery = (ROOT / "modules/settings/PresetGallery.qml").read_text()
        self.assertIn("model: Settings.families", gallery)
        self.assertNotIn("model: Settings.presets", gallery)
        settings = (ROOT / "services/Settings.qml").read_text()
        self.assertIn("readonly property var families: builtinPresets.filter(p => !p.variantOf)", settings)


class Ghost(unittest.TestCase):
    """GHOST, formerly MAXIMALIST (D34): the vector deck."""
    def test_polished_but_still_the_hud(self):
        v = json.loads((ROOT / "presets/ghost.json").read_text())["values"]
        self.assertEqual((v["config.surfaceStyle"], v["config.launcherStyle"], v["config.meterStyle"]), ("hud", "palette", "nerd"))
        self.assertEqual((v["config.barLabelStyle"], v["theme.font"]), ("nerd", "Iosevka Nerd Font"))   # Nerd glyphs by default (the user's call)
        self.assertIs(v["config.crtEffects"], True)
        self.assertEqual((v["theme.accent"], v["theme.bracketInk"], v["theme.critical"]), ("#f0f0f0", "#ffffff", "#ff3b3b"))   # D27: monochrome, red only for critical
        for key in ("theme.bg", "theme.fg", "theme.line", "theme.lineDim", "theme.fgDim", "theme.fgFaint"):
            c = v[key].lstrip("#")
            self.assertTrue(c[0:2] == c[2:4] == c[4:6], key + " is a grey")
        self.assertEqual(v["theme.fontDisplay"], "Fira Sans Condensed")     # packaged (ttf-fira-sans), not a font in ~/.fonts
        self.assertIn("ttf-fira-sans", (ROOT / "packaging/arch/PKGBUILD").read_text())
        # the old monochrome look is still a colour pack
        self.assertIn('name: "MONOCHROME"', (ROOT / "services/Themes.qml").read_text())


class RetrofutureVariants(unittest.TestCase):
    """NET DIVE (a dive into the net: teal black, aqua phosphor, amber corners) and CHROME CITY (a neon street: signal
    yellow, hot red frames, cyan for what is live, a glitch on arrival): the MAXIMALIST deck in two moods, under names of
    their own (no product named anywhere)."""

    def values(self, name):
        path = ROOT / f"presets/{name}.json"
        return json.loads((path if path.exists() else ROOT / f"presets/variants/{name}.json").read_text())

    def test_two_moods_of_the_same_deck(self):
        head = self.values("ghost")["values"]
        for name in ("net-dive", "chrome-city"):
            p = self.values(name)
            self.assertEqual(p["variantOf"], "GHOST")
            v = p["values"]
            for key in ("config.surfaceStyle", "config.barStyle", "config.launcherStyle", "config.controlStyle", "config.crtEffects"):
                self.assertEqual(v[key], head[key], name + " " + key)            # the same deck
            self.assertGreater(v["config.glow"], 0)                             # glow on the HUD (Box: hud as well as glass)
            self.assertNotEqual(v["theme.bracketInk"], head["theme.bracketInk"])
        self.assertEqual(self.values("net-dive")["values"]["theme.accent"], "#3cffd0")
        chrome = self.values("chrome-city")["values"]
        self.assertEqual((chrome["theme.accent"], chrome["theme.line"]), ("#f5e600", "#ff3e4d"))
        self.assertIs(chrome["config.glitch"], True)

    def test_the_adapters_know_them(self):
        import sys
        sys.path.insert(0, str(ROOT / "tests/shim"))
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import lock
        import tokens
        for name in ("NET DIVE", "CHROME CITY"):
            self.assertTrue(tokens.tokens(name)["border.active"])
            self.assertIn(name.lower().replace(" ", "-"), tokens.SCHEMES)
            self.assertTrue(lock.render(name))

    def test_glow_reaches_the_hud(self):
        self.assertIn('(Config.surfaceStyle === "glass" || Config.surfaceStyle === "hud")', (ROOT / "components/Box.qml").read_text())
        self.assertIn("Theme.bracketInk.a > 0 ? Theme.bracketInk : Theme.fg", (ROOT / "components/Brackets.qml").read_text())


class Vesper(unittest.TestCase):
    """VESPER (PRESETS D38): STANDARD toned down to sit with gothic wallpapers, clean and hypermodern, heading a family of its
    own (group Gothic) with LANTERN and ASHEN. STANDARD's structure; bone white on night stone, one garnet accent
    (readable as text), a vermilion of its own for what is critical, a book serif for the headings, finer corners, no colour
    taken from album art."""
    def test_standard_with_the_volume_down(self):
        std = json.loads((ROOT / "presets/standard.json").read_text())["values"]
        p = json.loads((ROOT / "presets/vesper.json").read_text())
        v = p["values"]
        self.assertEqual((p.get("variantOf"), p["group"]), (None, "Gothic"))
        for key in ("config.barStyle", "config.barPosition", "config.launcherStyle", "config.controlStyle", "config.barModules",
                    "config.tonal", "config.barIslands", "config.workspacePills", "config.desktopLayout"):
            self.assertEqual(v[key], std[key], key)                          # the same shell
        self.assertLess(v["theme.radius"], std["theme.radius"])
        self.assertEqual((v["config.mediaColorArt"], v["config.notificationColorImages"]), (False, False))
        self.assertEqual((v["theme.fontDisplay"], v["config.presetWallpaper"], v["config.terminalPalette"]), ("Crimson Pro", "vesper-supper-quiet.png", "shell"))
        self.assertIn("ttf-crimson-pro", (ROOT / "packaging/arch/PKGBUILD").read_text())
        for wall in ("vesper-nave.png", "lantern-nave.png", "ashen-nave.png"):     # the naves stay, to be chosen by hand
            self.assertTrue((ROOT / "assets/wallpapers" / wall).exists(), wall)

    def test_quiet_but_readable(self):
        v = json.loads((ROOT / "presets/vesper.json").read_text())["values"]
        self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.bg"]), 4.5)
        self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.onAccent"]), 4.5)
        self.assertGreaterEqual(contrast(v["theme.fg"], v["theme.panel"]), 7)
        self.assertGreaterEqual(contrast(v["theme.fgDim"], v["theme.panel"]), 4.5)
        r, g, b = (int(v["theme.accent"][i:i + 2], 16) for i in (1, 3, 5))
        self.assertLess(max(r, g, b) - min(r, g, b), 110)                    # toned down: not a saturated red
        self.assertNotEqual(v["theme.accent"], v["theme.critical"])

    def test_the_adapters_know_the_new_ones(self):
        import sys
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import lock
        import tokens
        self.assertEqual(tokens.tokens("VESPER")["border.active"].upper(), "#C2625C")
        for name in ["VESPER"] + list(OFFERED):
            self.assertIn(name.lower().replace(" ", "-"), tokens.SCHEMES, name)
            self.assertTrue(lock.render(name), name)


class FastSwitch(unittest.TestCase):
    def test_a_switch_writes_and_reloads_at_once(self):
        s = (ROOT / "services/Settings.qml").read_text()
        body = re.search(r"function applyPreset\(preset\) \{(.*?)\n    \}", s, re.S).group(1)
        self.assertIn("switchTo(", body)
        self.assertNotIn("applyPresetValues", body)                          # no live restyle first
        self.assertIn("Timer { id: presetReload; interval: 30;", s)
        self.assertIn("pushAfterReload: pushAfterReload", s)                 # the new shell pushes the look out
        self.assertIn("if (o.pushAfterReload === true)", s)
        switch = re.search(r"function switchTo\(presetValues, status\) \{(.*?)\n    \}", s, re.S).group(1)
        self.assertIn("item.noPreset && values.hasOwnProperty(id(item))", switch)   # your picture and the like stay
        self.assertIn('key !== "config.presetName"', switch)


class AppSchemes(unittest.TestCase):
    def test_text_can_be_read_on_every_surface(self):
        # the colours other programs get (KDE, GTK, the login screen): text on windows, views, fields and buttons. STARGLASS
        # once kept CIRRUS's light surfaces under its own light text (2026-12-05).
        schemes = json.loads((ROOT / "assets/frames.json").read_text())["schemes"]
        low = [f"{k}: {role} {round(contrast(s['text'], s[role]), 2)}" for k, s in schemes.items()
               for role in ("window", "base", "alt_base", "button") if role in s and contrast(s["text"], s[role]) < 4.5]
        self.assertEqual(low, [])


class Saccharin(unittest.TestCase):
    """SACCHARIN (the user, 2026-12-23: "jeszcze jeden pastelowy preset w tym stylu", variant A of three): dark plum, pastel
    pink and periwinkle, a heart on the current workspace, the marionette behind everything."""

    def test_as_it_was_picked(self):
        p = json.loads((ROOT / "presets/saccharin.json").read_text())
        v = p["values"]
        self.assertEqual((v["theme.accent"], v["config.presetScene"], v["config.workspaceHeart"], v["config.workspacePills"]), ("#ffa3cb", "saccharin-marionette", True, True))
        for ground in ("theme.bg", "theme.bgRaised", "theme.surface", "theme.panel"):
            self.assertGreaterEqual(contrast(v["theme.fg"], v[ground]), 7, ground)
            self.assertGreaterEqual(contrast(v["theme.fgDim"], v[ground]), 4.5, ground)
        self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.onAccent"]), 4.5)
        self.assertGreaterEqual(contrast(v["theme.critical"], v["theme.bg"]), 4.5)
        frames = json.loads((ROOT / "assets/frames.json").read_text())
        self.assertEqual(frames["presets"]["saccharin"]["border.active"].lower(), v["theme.accent"])
        self.assertEqual(frames["schemes"]["saccharin"]["highlight"].lower(), v["theme.accent"])


class LockLooks(unittest.TestCase):
    def test_every_preset_has_a_lock_and_login_look(self):
        # the lock screen and the login screen (assets/locks.json, by look key); VESPER and the sub-presets had none until
        # 2026-12-05, so their login screen came without its picture or clock font
        import subprocess
        locks = json.loads((ROOT / "assets/locks.json").read_text())["locks"]
        missing = []
        for slug in json.loads((ROOT / "presets/index.json").read_text()):
            name = json.loads((ROOT / f"presets/{slug}.json").read_text())["name"]
            key = json.loads(subprocess.run([str(ROOT / "bin/zoria-helper"), "adapter", "scheme", name], capture_output=True, text=True,
                                            check=True).stdout)["key"]
            look = locks.get(key)
            if look is None:
                missing.append(f"{name} ({key})")
            elif look["background"] not in (None, "screenshot") and not picture(look["background"]).exists():
                missing.append(f"{name}: no {look['background']}")
        self.assertEqual(missing, [])

    def test_the_login_screen_shows_the_scene_the_desktop_its_quiet_twin(self):
        # ROADMAP 20 (2026-12-05): every preset's login screen (SDDM) shows its pixel-art scene, "greeter" in assets/locks.json;
        # the desktop shows the same place with no one in it (config.presetWallpaper); the lock screen keeps its background
        import subprocess
        locks = json.loads((ROOT / "assets/locks.json").read_text())["locks"]
        for slug in json.loads((ROOT / "presets/index.json").read_text()):
            p = json.loads((ROOT / f"presets/{slug}.json").read_text())
            key = json.loads(subprocess.run([str(ROOT / "bin/zoria-helper"), "adapter", "scheme", p["name"]], capture_output=True, text=True,
                                            check=True).stdout)["key"]
            greeter = locks[key]["greeter"]
            self.assertTrue(picture(greeter).is_file(), greeter)
            if greeter.startswith("scene:"):                                  # SACCHARIN: a living desktop, and its still at the login
                self.assertEqual(p["values"]["config.presetScene"], greeter[6:], slug)
            else:
                self.assertEqual(p["values"]["config.presetWallpaper"], greeter.replace(".png", "-quiet.png"), slug)
            shown = subprocess.run([str(ROOT / "bin/zoria-helper"), "adapter", "sddm", "wallpaper", p["name"]], capture_output=True,
                                   text=True, check=True).stdout.strip()
            self.assertEqual(shown, str(picture(greeter)), slug)


class WonderlandSurrealism(unittest.TestCase):
    """WONDERLAND, TEA PARTY and RED COURT: Wonderland surrealism with warped chessboard trim, pocket-watch ornaments,
    dreamlike ritual motion and original pixel-art garden scenes."""

    def test_wonderland_family_and_surrealist_chrome(self):
        lg = json.loads((ROOT / "presets/looking-glass.json").read_text())
        self.assertEqual((lg["name"], lg["group"], lg.get("variantOf")), ("WONDERLAND", "Surreal", None))
        for slug, name in (("looking-glass", "WONDERLAND"), ("tea-party", "TEA PARTY"), ("red-court", "RED COURT")):
            p = json.loads((ROOT / f"presets/{slug}.json").read_text())
            v = p["values"]
            self.assertIs(v["config.checkerTrim"], True, name)
            self.assertIs(v["config.barCenterClock"], True, name)
            self.assertIs(v["config.barClockOrnaments"], True, name)
            self.assertEqual(v["config.launcherStyle"], "looking-glass", name)
            self.assertEqual(v["config.controlStyle"], "looking-glass", name)
            self.assertNotIn("config.workspaceNames", v, name)
            self.assertEqual(v["config.motionStyle"], "ritual", name)
            self.assertGreaterEqual(contrast(v["theme.fg"], v["theme.bg"]), 7, name)
            self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.onAccent"]), 4.5, name)
        self.assertIn('kind === "wonderland"', (ROOT / "components/Ornament.qml").read_text())
        self.assertIn("id: checkerCanvas", (ROOT / "components/Box.qml").read_text())
        self.assertTrue((ROOT / "modules/launcher/LookingGlassLauncher.qml").is_file())
        self.assertTrue((ROOT / "modules/launcher/CommandCenter.qml").is_file())


class Redline(unittest.TestCase):
    """REDLINE (group Neon): a rainy rooftop under red signs. A slim top bar of small rounded chips, each group's island in
    a colour of its own (config.barIslandTints), a pixel monospace that keeps the Nerd glyphs (Terminus, with the
    packaged Symbols Nerd Font behind it), dashed pixel frames (config.borderDash), light scanlines and a floating dock."""
    def test_neon_chips_on_a_violet_night(self):
        p = json.loads((ROOT / "presets/redline.json").read_text())
        v = p["values"]
        self.assertEqual((p["name"], p["group"], p.get("variantOf")), ("REDLINE", "Neon", None))
        self.assertEqual((v["config.barIslands"], v["config.barPosition"], v["config.desktopLayout"], v["config.dockStyle"]),
                         (True, "top", "panel+dock", "floating"))
        self.assertTrue(32 <= v["config.barHeight"] <= 36)
        self.assertEqual((v["theme.accent"], v["theme.onAccent"], v["theme.liveColor"], v["theme.amber"]), ("#ff2a55", "#0c0a10", "#19b39b", "#f2d43a"))
        tints = v["config.barIslandTints"]
        self.assertEqual(set(tints.values()), {"#ff2a55", "#19b39b", "#f2d43a", "#46b8ff", v["theme.fg"]})
        self.assertLessEqual(set(tints), set(re.search(r"barGroups: \[([^\]]*)\]", (ROOT / "config/Config.qml").read_text()).group(1)
                                                  .replace('"', "").replace(" ", "").split(",")))
        for tint in tints.values():                                          # the text on each island's wash of its colour
            mixed = "#" + "".join(f"{round(a + (b - a) * 0.2):02x}" for a, b in
                                  zip(*(([int(h[i:i + 2], 16) for i in (1, 3, 5)]) for h in (v["theme.bg"], tint))))
            self.assertGreaterEqual(contrast(v["theme.fg"], mixed), 7, tint)
        self.assertGreaterEqual(contrast(v["theme.fg"], v["theme.bg"]), 7)
        self.assertGreaterEqual(contrast(v["theme.fgDim"], v["theme.bgRaised"]), 4.5)
        self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.onAccent"]), 4.5)
        self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.bg"]), 4.5)
        self.assertNotEqual(v["theme.accent"], v["theme.critical"])
        self.assertEqual((v["theme.font"], v["theme.terminalFont"]), ("Terminus", "Terminus"))
        self.assertIn("terminus-font", (ROOT / "packaging/arch/PKGBUILD").read_text())
        self.assertGreater(v["config.borderDash"], 0)
        self.assertIs(v["config.crtEffects"], True)
        self.assertLessEqual(v["config.scanlineOpacity"], 0.1)              # a light CRT mood
        self.assertEqual(v["config.presetWallpaper"], "redline-rooftop-quiet.png")

    def test_the_new_knobs_are_wired(self):
        box = (ROOT / "components/Box.qml").read_text()
        self.assertIn("Config.borderDash > 0", box)
        self.assertIn("strokeStyle: ShapePath.DashLine", box)
        self.assertIn("Config.barIslandTints", (ROOT / "modules/bar/Bar.qml").read_text())
        s = (ROOT / "services/Settings.qml").read_text()
        self.assertIn('key: "barIslandTints", type: "map"', s)
        self.assertIn('key: "borderDash", type: "int"', s)

    def test_frame_scheme_and_login(self):
        frames = json.loads((ROOT / "assets/frames.json").read_text())
        self.assertEqual(frames["presets"]["redline"]["border.active"].lower(), "#ff2a55")
        self.assertEqual(frames["schemes"]["redline"]["highlight"].lower(), "#ff2a55")
        locks = json.loads((ROOT / "assets/locks.json").read_text())["locks"]
        self.assertEqual(locks["redline"]["greeter"], "redline-rooftop.png")

    def test_its_two_keep_the_chips_in_their_own_light(self):
        # PRESETS D53 (2026-12-19): DAWNWATCH, the night over (a light look); MIASMA, the roof in a fog. REDLINE's chips,
        # each island a colour of its own that the text still reads on, the dashed frames, the rooftop at their hour
        head = json.loads((ROOT / "presets/redline.json").read_text())["values"]
        locks = json.loads((ROOT / "assets/locks.json").read_text())["locks"]
        for slug, light in (("dawnwatch", True), ("miasma", False)):
            p = json.loads((ROOT / f"presets/{slug}.json").read_text())
            v = p["values"]
            self.assertEqual((p["variantOf"], p["group"]), ("REDLINE", "Neon"), slug)
            for key in ("config.barIslands", "config.barHeight", "config.borderDash", "config.dockStyle", "theme.terminalFont"):
                self.assertEqual(v[key], head[key], slug + " " + key)
            self.assertEqual(contrast(v["theme.bg"], "#000000") > contrast(v["theme.bg"], "#ffffff"), light, slug)
            tints = v["config.barIslandTints"]
            self.assertEqual(set(tints), set(head["config.barIslandTints"]), slug)
            self.assertNotEqual(set(tints.values()), set(head["config.barIslandTints"].values()), slug)
            for tint in tints.values():
                mixed = "#" + "".join(f"{round(a + (b - a) * 0.2):02x}" for a, b in
                                      zip(*(([int(h[i:i + 2], 16) for i in (1, 3, 5)]) for h in (v["theme.bg"], tint))))
                self.assertGreaterEqual(contrast(v["theme.fg"], mixed), 7, f"{slug} {tint}")
            self.assertGreaterEqual(contrast(v["theme.accent"], v["theme.bg"]), 4.5, slug)
            self.assertGreaterEqual(contrast(v["theme.fgDim"], v["theme.bgRaised"]), 4.5, slug)
            self.assertLessEqual(v["config.scanlineOpacity"], 0.1, slug)
            self.assertEqual(v["config.presetWallpaper"], f"{slug}-rooftop-quiet.png")
            self.assertEqual(locks[slug]["greeter"], f"{slug}-rooftop.png")
        self.assertIn('add("dawnwatch-rooftop"', (ROOT / "tools/assets/scenes.hpp").read_text())


class ReadsAsOne(unittest.TestCase):
    """What the review of every preset (2026-12-25) put right."""
    def test_the_faint_text_can_be_read(self):
        for p in presets():
            v = p["values"]
            if p["name"] in ("GHOST", "ABYSSAL", "TUNGSTEN", "PORCELAIN", "LICHEN", "VERDIGRIS", "HALCYON", "KILN"):
                for ground in ("theme.bg", "theme.bgAlt", "theme.surface"):
                    self.assertGreaterEqual(contrast(v["theme.fgFaint"], v.get(ground, v["theme.bg"])), 3, p["name"] + " " + ground)
                self.assertGreater(contrast(v["theme.fgDim"], v["theme.bg"]), contrast(v["theme.fgFaint"], v["theme.bg"]), p["name"])

    def test_the_smooth_meters_wear_the_preset(self):
        for f in ("components/AsciiBar.qml", "components/AsciiSlider.qml", "components/GlossMeter.qml"):
            self.assertNotIn("#2ec46b", (ROOT / f).read_text(), f)
        green = [p["name"] for p in presets() if p["values"].get("theme.meterFill") == "#2ec46b"]
        self.assertEqual(green, ["CIRRUS"])

    def test_the_session_screen_says_the_date_once(self):
        s = (ROOT / "modules/osd/SessionScreen.qml").read_text()
        self.assertNotIn("Qt.formatDateTime(root.now, Config.clockFormat)", s)

    def test_a_thumbnail_never_borrows_the_running_presets_ground(self):
        self.assertIn('key === "theme.surface" || key === "theme.panel" ? values["theme.bg"]', (ROOT / "modules/settings/PresetGallery.qml").read_text())


if __name__ == "__main__":
    unittest.main()
