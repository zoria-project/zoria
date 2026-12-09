"""Acceptance checks (PRESETS 2.13, 3.13, 10.13) that can be made without a screen: parse the preset bundles."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = (ROOT / "services/Settings.qml").read_text()
sys.path.insert(0, str(ROOT / "tests/shim"))
sys.path.insert(0, str(ROOT / "tests/shim"))
import tokens as T  # noqa: E402
import presets as P  # noqa: E402

PRESETS = P.load()                          # presets/<name>.json: the built-in presets as data


def bundle(name):
    """One preset's values, each as the text it is written as (strings without quotes)."""
    import json
    return {k: v if isinstance(v, str) else json.dumps(v) for k, v in P.bundle(name).items()}


def bundle_text(name):
    import json
    return json.dumps(P.bundle(name))


def lum(h):
    h = h.lstrip("#")[-6:]
    c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    c = [x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]


def contrast(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


class Blackout(unittest.TestCase):
    b = bundle("BLACKOUT")

    def test_true_black_flat_square(self):
        for k in ("theme.bg", "theme.bgAlt"):
            self.assertEqual(self.b[k], "#000000")
        for k in ("opacityBar", "opacityDock", "opacityPanel", "opacityOverlay"):
            self.assertEqual(self.b["theme." + k], "1")
        self.assertEqual(self.b["theme.radius"], "0")
        self.assertEqual(self.b["theme.shadow"], "0")
        self.assertEqual(self.b["config.crtEffects"], "false")

    def test_colour_only_for_state_and_selection_inverts(self):
        self.assertEqual((self.b["theme.accent"], self.b["theme.onAccent"]), ("#ffffff", "#000000"))

    def test_native_tokens_square_and_unshadowed(self):
        t = T.tokens("blackout")
        self.assertEqual((t["radius"], t["shadow"], t["blur"], t["gap.in"]), (0, None, None, 0))


class Terminal(unittest.TestCase):
    b = bundle("TERMINAL")

    def test_bar_is_one_row_plus_two(self):
        self.assertEqual(int(self.b["config.barHeight"]), int(self.b["theme.fontNormal"]) + 6)  # 12px font, 16px row, +2 margin of 4

    def test_text_only(self):
        self.assertEqual(self.b["config.dockStyle"], "none")
        self.assertEqual(self.b["config.iconStyle"], "mono")
        self.assertEqual(self.b["config.motionStyle"], "none")
        self.assertEqual(self.b["theme.anim"], "0")

    def test_tiled_by_default(self):
        self.assertEqual(T.tokens("terminal")["win.default"], "tiled")


class Graphite(unittest.TestCase):
    b = bundle("GRAPHITE FLOW")

    def test_one_panel_no_dock_no_glass(self):
        self.assertEqual(self.b["config.desktopLayout"], "panel")
        self.assertEqual(self.b["config.dockStyle"], "none")
        self.assertEqual(self.b["config.surfaceStyle"], "flat")
        self.assertEqual(self.b["theme.brackets"], "false")
        self.assertEqual(self.b["theme.opacityBar"], "1")

    def test_four_pixel_grid(self):
        for k in ("theme.pad", "theme.gap", "config.barHeight", "config.panelIconSize"):
            self.assertEqual(int(self.b[k]) % 4, 0, k)


class Removed(unittest.TestCase):
    """OCCULT and NOIR were taken out (PRESETS D24): no preset file, nothing in the shell that only they used, and a
    settings file that still names one of them starts again from STANDARD."""

    def test_no_preset_files_and_not_in_the_index(self):
        import json
        for name in ("occult", "noir"):
            self.assertFalse((ROOT / f"presets/{name}.json").exists(), name)
            self.assertNotIn(name, json.loads((ROOT / "presets/index.json").read_text()))

    def test_nothing_of_theirs_is_left_in_the_shell(self):
        gone = ["occult.js", "Ledger", "PageBar", "PageSpread", "Desk {", "Vitals", "Tidings", "Strain", "SmallCaps", "Sigil {", "ParchmentPane",
                "surfaceStyle === \"relic\"", "Config.vocabulary", "Ui.insight", "decoCorners", "marqueeOn", "blindsOn", "deskWidgets"]
        for f in list((ROOT / "modules").rglob("*.qml")) + list((ROOT / "components").rglob("*.qml")) + list((ROOT / "services").rglob("*.qml")) + [ROOT / "shell.qml"]:
            text = f.read_text()
            for word in gone:
                self.assertNotIn(word, text, f"{word} in {f.relative_to(ROOT)}")

    def test_a_saved_occult_or_noir_falls_back_to_standard(self):
        self.assertIn('readonly property var removedPresets: ["OCCULT", "NOIR"]', SRC)
        self.assertIn('builtinPresets.find(p => p.name === "STANDARD")', SRC)

    def test_no_scheme_frame_or_palette_left(self):
        import json
        pal = json.loads((ROOT / "assets/terminal-palettes.json").read_text())
        for key in ("occult", "noir", "occult-eye"):
            self.assertNotIn(key, pal)
            self.assertNotIn(key, T.SCHEMES)


class Contrast(unittest.TestCase):
    def test_body_text_and_selection(self):
        for name in ("BLACKOUT", "TERMINAL", "GRAPHITE FLOW", "MIDNIGHT"):
            b = bundle(name)
            self.assertGreaterEqual(contrast(b["theme.fg"], b["theme.bg"]), 4.5, name)
            self.assertGreaterEqual(contrast(b["theme.onAccent"], b["theme.accent"]), 4.5, name)
            self.assertGreaterEqual(contrast(b["theme.fgDim"], b["theme.bg"]), 3.0, name)


class Aliases(unittest.TestCase):
    def test_shell_ids_resolve(self):
        self.assertEqual(T.tokens("graphite")["radius"], 12)
        self.assertEqual(T.tokens("GRAPHITE FLOW")["radius"], 12)


class DesktopLayer(unittest.TestCase):
    def test_desktop_icons_are_wired_and_registered(self):
        self.assertTrue((ROOT / "modules/desktop/DesktopIcons.qml").exists())
        for key in ("desktopIconsOn", "desktopIconSide", "desktopIconItems", "desktopIconSize"):
            self.assertRegex(SRC, rf'key: "{key}"')
        self.assertIn('"config.desktopIconsOn": true', bundle_text("DRAWERS"))

    def test_icon_layer_reads_mountpoints_plural(self):
        text = (ROOT / "modules/desktop/DesktopIcons.qml").read_text()
        self.assertIn("MOUNTPOINTS", text)


VGA = {"#000000", "#0000aa", "#00aa00", "#00aaaa", "#aa0000", "#aa00aa", "#aa5500", "#aaaaaa",
       "#555555", "#5555ff", "#55ff55", "#55ffff", "#ff5555", "#ff55ff", "#ffff55", "#ffffff"}


class TextModeTests(unittest.TestCase):
    """PRESETS 4 and 5: the 3270 and DOS bundles, their axes, and the knobs and enum values the shell needs."""

    def test_dos_uses_only_the_sixteen_vga_colours(self):
        b = bundle("VGA BLUE")
        colours = {v.lower() for k, v in b.items() if k.startswith("theme.") and isinstance(v, str) and v.startswith("#")
                   and k not in ("theme.scrim", "theme.shadowColor")}
        self.assertTrue(colours <= VGA, colours - VGA)

    def test_3270_palette_is_the_doc_palette(self):
        b = bundle("MAINFRAME GREEN")
        self.assertEqual((b["theme.bg"], b["theme.fg"], b["theme.high"], b["theme.accent"], b["theme.onAccent"]),
                         ("#000000", "#33ff33", "#b8ffb8", "#33ff33", "#000000"))     # reverse video: green ground, black ink
        for fg in ("theme.fg", "theme.fgDim", "theme.high", "theme.critical", "theme.amber"):
            self.assertGreaterEqual(contrast(b[fg], b["theme.bg"]), 4.5, fg)

    def test_dos_text_is_readable_on_blue_and_on_grey(self):
        b = bundle("VGA BLUE")
        self.assertGreaterEqual(contrast(b["theme.fg"], b["theme.bg"]), 4.5)
        self.assertGreaterEqual(contrast(b["theme.fgDim"], b["theme.bg"]), 4.5)
        self.assertGreaterEqual(contrast(b["theme.panelInk"], b["theme.panel"]), 4.5)
        self.assertGreaterEqual(contrast(b["theme.onAccent"], b["theme.accent"]), 4.5)

    def test_axes(self):
        i, d = bundle("MAINFRAME GREEN"), bundle("VGA BLUE")
        self.assertEqual((i["config.surfaceStyle"], i["config.barStyle"], i["config.launcherStyle"], i["config.motionStyle"]),
                         ("cell", "oia", "menu-numbered", "none"))
        self.assertEqual((d["config.surfaceStyle"], d["config.barStyle"], d["config.dockStyle"], d["config.launcherStyle"]),
                         ("cell", "menubar", "fkeys", "run"))
        self.assertEqual((i["config.cellGrid"], d["config.cellGrid"]), ("true", "true"))
        self.assertEqual(d["config.shadowCells"], "2")                  # the doc's 2 columns by 1 row
        self.assertEqual(d["theme.shadow"], "16")                        # windows leave room for it

    def test_bars_are_whole_rows_of_the_font_cell(self):
        # Terminus 18 px is 10 x 18, the DOS VGA font 16 px is 8 x 16 (config/Cell.qml measures the same).
        self.assertEqual(int(bundle("MAINFRAME GREEN")["config.barHeight"]) % 18, 0)
        self.assertEqual(int(bundle("VGA BLUE")["config.barHeight"]) % 16, 0)

    def test_enum_values_and_knobs_are_registered(self):
        for value in ('"cell"', '"oia"', '"menubar"', '"fkeys"', '"menu-numbered"', '"run"'):
            self.assertIn(value, SRC)
        for key in ("phosphor", "cellScale", "oiaShow", "pfRowShow", "dotLeaders", "launcherNumbered", "fkeyBarShow",
                    "hotkeyHighlight", "shadowCells", "bordersDouble", "flicker", "bloom", "curvature", "colorVariant",
                    "speakerBeep", "bootMemtest"):
            self.assertIn(f'key: "{key}"', SRC, key)
            self.assertIn(f"property", (ROOT / "config/Config.qml").read_text())
            self.assertRegex((ROOT / "config/Config.qml").read_text(), rf"property \w+ {key}\b")

    def test_phosphors_recolour_the_toolkit_scheme_and_the_terminal(self):
        import json
        sc = T.scheme("ibm-3270")[1]
        amber = T.with_phosphor(sc, "amber")
        self.assertEqual((amber["text"], amber["highlight"]), ("#FFB000", "#FFB000"))
        self.assertEqual(T.with_phosphor(sc, "green"), dict(sc, **T.PHOSPHORS["green"], highlight="#33FF33", focus="#33FF33"))
        self.assertIs(T.with_phosphor(T.scheme("midnight")[1], "amber"), T.scheme("midnight")[1])      # only the 3270 scheme changes
        pal = json.loads((ROOT / "assets/terminal-palettes.json").read_text())
        self.assertEqual(pal["ibm-amber"][1], "#ffb000")
        for name in ("green", "amber", "white"):
            self.assertIn(f"{name}: {{ fg:", SRC)
            self.assertGreaterEqual(contrast(T.PHOSPHORS[name]["text"], "#000000"), 7)
            self.assertGreaterEqual(contrast(T.PHOSPHORS[name]["dim"], "#000000"), 4.5)

    def test_public_names_are_neutral_and_old_names_still_resolve(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import apply as A
        for public, key in (("MAINFRAME GREEN", "ibm-3270"), ("VGA BLUE", "ms-dos"), ("SKY GLASS", "aero"), ("SLAB WORKSPACE", "nextstep"),
                            ("PROGMAN", "win31"), ("DRAWERS", "amiga"), ("BLACK/RED", "bsd")):
            self.assertIn(public, P.names() + [v["name"] for v in P.variants()])      # a family, or a former sub-preset (D33)
            self.assertEqual(A.tokens_key(public), key)
            self.assertEqual(T.public_name(key), public)
        for old in ("IBM 3270", "MS-DOS", "AERO", "FRUTIGER", "NEXTSTEP", "WINDOWS 3.1", "AMIGA WORKBENCH", "BLACK/RED BSD"):
            self.assertNotIn(old, P.names())                                         # a preset is never shown under a third-party name
            self.assertIn(A.tokens_key(old), T.PRESETS)                              # but a saved setting that names it still works
            self.assertIn(f'"{old}": "', SRC.split("formerPresetNames")[1].split("})")[0])   # and so does the shell's
        shown = " ".join(re.findall(r'(?:name|about): "([^"]*)"', SRC) + [p["name"] + " " + p["about"] for p in PRESETS])
        for mark in ("IBM", "NeXT", "NEXTSTEP", "Windows", "macOS", "Amiga", "AMIGA", "Commodore", "Apple", "Plasma", "Win7", "Frutiger", "FRUTIGER"):
            self.assertNotIn(mark, shown, mark)

    # what a third-party product is called, in any of the ways the UI could spell it (PRESETS 0.10)
    MARKS = re.compile(r"\b(Windows ?(?:3|7|95|98|XP|NT|Vista|10|11)|Microsoft|Win ?7|Win ?31|NeXT|NEXTSTEP|NeXTSTEP|Amiga|AMIGA|Workbench|IBM|ISPF|3270|MS-DOS|DOS|Plasma|macOS|Mac ?OS|"
                       r"Tahoe|Aero|AERO|Apple|Commodore|Plan 9|BSD|Topaz|Fixedsys|Segoe|Program Manager|Motif|Frutiger|FRUTIGER|Liquid Glass)\b")

    def test_no_choice_in_settings_reads_as_a_product_name(self):
        """Every value of every list in the settings window, as settingsPages.js option() shows it."""
        pages = (ROOT / "modules/settings/settingsPages.js").read_text()
        block = re.search(r"var optionNames = \{(.*?)\n\}", pages, re.S).group(1)
        names = {k.strip('"'): v for k, v in re.findall(r'("[^"]+"|\w+)\s*:\s*"([^"]*)"', block)}

        def option(o, key):                                  # settingsPages.js option(o, key)
            if f"{key}.{o}" in names:
                return names[f"{key}.{o}"]
            if o in names:
                return names[o]
            return "—" if o == "" else o.replace("-", " ").capitalize() if re.fullmatch(r"[a-z][a-z-]*", o) else o
        seen = 0
        for m in re.finditer(r'key: "(\w+)"((?:(?!key: ).)*?)options: ([^\n]*?\[[^\]]*\])', SRC, re.S):
            key = m.group(1)
            for o in re.findall(r'"([^"]*)"', m.group(3)):
                seen += 1
                if key == "metaKey" and o == "plasma":       # the KDE session's own launcher, by its name: it is that program
                    continue
                self.assertIsNone(self.MARKS.search(option(o, key)), f"{key}: {o} -> {option(o, key)}")
        self.assertGreater(seen, 100)
        labels = re.findall(r'label: "([^"]*)"', SRC)
        self.assertGreater(len(labels), 250)
        for label in labels:
            self.assertIsNone(self.MARKS.search(label), label)

    def test_files_the_desktop_lists_by_name_carry_no_product_name(self):
        """Cursor themes and wallpapers show up by name in pickers outside the shell too."""
        for theme in (ROOT / "assets/cursors").iterdir():
            text = (theme / "index.theme").read_text()
            self.assertIsNone(self.MARKS.search(theme.name.replace("-", " ").title()), theme.name)
            self.assertNotRegex(theme.name, r"aero|win31|amiga|ibm|ms-dos|nextstep|bsd")
            self.assertIn(f"Name={theme.name}", text)
        for picture in (ROOT / "assets/wallpapers").glob("*.png"):
            self.assertNotRegex(picture.name, r"aero|win|amiga|ibm|dos|nextstep|bsd|frutiger")
        for key in T.PRESETS:
            self.assertIsNone(self.MARKS.search(T.public_name(key)), key)
            self.assertNotRegex(T.public_slug(key), r"aero|win31|amiga|ibm|ms-dos|nextstep|bsd")

    def test_the_shell_shows_no_product_name_in_its_own_text(self):
        """Text written into QML and JS. Comments, and ids in capitals (old preset names that still resolve, "AERO HOME"),
        may name what a look comes from."""
        allowed = ("Plasma's own locker", "Plasma's launcher", "X-Plasma-", "Segoe UI")   # the KDE locker and launcher it
        found = []                                                                      # really is; KWin keys; a font fallback
        for f in sorted([*(ROOT / "modules").rglob("*.qml"), *(ROOT / "modules").rglob("*.js"), *(ROOT / "services").rglob("*.qml"),
                         *(ROOT / "components").rglob("*.qml"), ROOT / "shell.qml"]):
            for n, line in enumerate(f.read_text().splitlines(), 1):
                if line.lstrip().startswith("//"):
                    continue
                for s in re.findall(r'"([^"]*)"', line.split(" // ")[0]):
                    if self.MARKS.search(s) and not re.fullmatch(r"[A-Z0-9 ./_-]+", s) and not any(x in s for x in allowed):
                        found.append(f"{f.relative_to(ROOT)}:{n}: {s}")
        self.assertEqual(found, [])

    def test_adapters_know_both_presets(self):
        for name in ("ibm", "3270", "dos", "msdos"):
            self.assertIn(T.ALIASES[name], T.PRESETS)
        self.assertEqual(T.tokens("ibm-3270")["border.style"], "single")
        self.assertEqual(T.tokens("ms-dos")["border.style"], "double")
        self.assertEqual(T.scheme("ms-dos")[1]["base_text"], "#AAAAAA")     # lists are grey on blue, dialogs black on grey


class GlassAndModernAdapters(unittest.TestCase):
    """PRESETS 7-11, 16: frame tokens and toolkit schemes for the five presets of build step 9."""

    NAMES = ("porcelain", "aurora-glass", "neon-noir", "polar-light", "bsd")

    def test_every_shell_preset_name_resolves(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import apply as A
        for shell_name, key in (("PORCELAIN", "porcelain"), ("AURORA GLASS", "aurora-glass"), ("NEON NOIR", "neon-noir"),
                                ("POLAR LIGHT", "polar-light"), ("BLACK/RED", "bsd")):
            self.assertEqual(A.tokens_key(shell_name), key)
            self.assertIn(key, T.PRESETS)
            self.assertEqual(T.scheme(key)[0], key)

    def test_schemes_match_the_doc(self):
        for key, window, highlight in (("porcelain", "#F6F3ED", "#C4420A"), ("aurora-glass", "#1B2260", "#4A5BE8"),
                                       ("neon-noir", "#1A0D33", "#8A2BE2"), ("polar-light", "#F4F8FB", "#D6E8FA"),
                                       ("bsd", "#181818", "#AB2B28")):
            sc = T.scheme(key)[1]
            self.assertEqual((sc["window"], sc["highlight"]), (window, highlight), key)
            self.assertGreaterEqual(contrast(sc["text"], sc["window"]), 7, key)
            self.assertGreaterEqual(contrast(sc["highlight_text"], sc["highlight"]), 4.5, key)
        self.assertFalse(T.scheme("polar-light")[1]["dark"])           # a light preset, not a dark one

    def test_hyprland_gets_the_gradient_border_and_the_squircle(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import apply as A
        text = A.apply("hyprland", "neon-noir", dry_run=True)[0]
        self.assertIn("col.active_border = rgba(ff2bd6ff) rgba(00f0ffff) 45deg", text)
        self.assertIn("rounding_power = 4", A.apply("hyprland", "porcelain", dry_run=True)[0])
        self.assertIn("vibrancy = 0.4", A.apply("hyprland", "aurora-glass", dry_run=True)[0])

    def test_wayfire_says_what_it_cannot_draw(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import apply as A
        log = " ".join(A.apply("wayfire", "aurora-glass", dry_run=True)[1])
        self.assertIn("gradient", log)
        self.assertIn("squircle", log)


class RetroDocks(unittest.TestCase):
    """PRESETS 12.8, 13.8: the NEXTSTEP utility tiles and the Windows 3.1 icon row."""

    def test_nextstep_dock_carries_the_utility_tiles(self):
        b = bundle("SLAB WORKSPACE")
        self.assertEqual((b["config.dockStyle"], b["config.dockTiles"]), ("nextstep", "true"))
        self.assertEqual(b["config.barModules"], '["launcher"]')            # the strip keeps only the menu button
        dock = (ROOT / "modules/dock/Dock.qml").read_text()
        for tile in ("tileClock", "tileLoad", "tileBattery", "tileTrash"):
            self.assertIn(tile, dock)
        self.assertTrue((ROOT / "modules/dock/UtilityTile.qml").exists())
        for tile in ("tileMail", "tileTray"):
            self.assertIn(tile, dock)

    def test_nextstep_launcher_is_a_column_browser(self):
        self.assertEqual((bundle("SLAB WORKSPACE")["config.launcherStyle"], bundle("SLAB WORKSPACE")["config.columnBrowser"]), ("nextstep", "true"))
        text = (ROOT / "modules/launcher/ColumnBrowser.qml").read_text()
        for label in ("Applications", "Windows", "Files", "Commands", "Clipboard", "Panels"):    # the first column of the doc
            self.assertIn(f'label: "{label}"', text)
        self.assertIn("colW: 160", text)
        self.assertIn("handle(key)", text)                                  # Left / Right / Up / Down / Enter
        self.assertIn("nbLoader.item.handle", (ROOT / "modules/launcher/Launcher.qml").read_text())

    def test_win31_program_manager_is_group_windows(self):
        b = bundle("PROGMAN")
        self.assertEqual((b["config.launcherStyle"], b["config.programGroups"], b["config.barMenus"]), ("program-manager", "true", "true"))
        text = (ROOT / "modules/launcher/GroupWindows.qml").read_text()
        self.assertIn("onDoubleClicked", text)                            # a double-click starts the application
        self.assertIn("categoryGroups", text)                             # groups are the launcher's own categories

    def test_win31_has_a_top_menu_bar_and_an_icon_row(self):
        b = bundle("PROGMAN")
        self.assertEqual((b["config.dockStyle"], b["config.barPosition"], b["config.desktopLayout"]), ("iconrow", "top", "panel+dock"))
        self.assertIn('"iconrow"', SRC)
        self.assertIn("IconRow {}", (ROOT / "shell.qml").read_text())
        self.assertIn("Windows.isMinimized", (ROOT / "modules/dock/IconRow.qml").read_text())     # the row is the minimised windows


class PorcelainInteractions(unittest.TestCase):
    """PRESETS 7.8: dock magnification and the Search / Apps tabs of the search-and-apps launcher."""

    def test_porcelain_turns_them_on_and_they_are_knobs(self):
        b = bundle("PORCELAIN")
        self.assertEqual((b["config.dockMagnify"], b["config.launcherAppsTab"], b["config.launcherStyle"]), ("true", "true", "palette"))
        for key in ("dockMagnify", "launcherAppsTab"):
            self.assertRegex(SRC, rf'key: "{key}"')
            self.assertRegex((ROOT / "config/Config.qml").read_text(), rf"property bool {key}\b")

    def test_the_bar_names_the_focused_app(self):
        self.assertEqual(bundle("PORCELAIN")["config.barAppName"], "true")
        self.assertIn("Font.DemiBold", (ROOT / "modules/bar/Bar.qml").read_text())

    def test_the_magnification_is_a_bell_not_a_step(self):
        dock = (ROOT / "modules/dock/Dock.qml").read_text()
        self.assertIn("Math.exp(", dock)
        self.assertIn("Easing.OutBack", dock)

    def test_the_apps_view_lists_every_application_and_launches_through_launchApp(self):
        launcher = (ROOT / "modules/launcher/Launcher.qml").read_text()
        self.assertIn("model: root.apps", launcher)
        self.assertIn("root.launchApp(appTile.modelData)", launcher)


class PorcelainAppearance(unittest.TestCase):
    def test_the_dark_scheme_is_the_doc_override(self):
        sc = T.SCHEMES["porcelain-dark"]
        self.assertEqual((sc["base"], sc["text"], sc["link"], sc["highlight"]), ("#1C1C1E", "#F5F5F7", "#0A84FF", "#1F4F8F"))
        self.assertGreaterEqual(contrast(sc["text"], sc["window"]), 7)
        self.assertIs(T.with_appearance("porcelain", T.SCHEMES["porcelain"], "dark"), sc)
        self.assertIs(T.with_appearance("midnight", T.SCHEMES["midnight"], "dark"), T.SCHEMES["midnight"])      # other presets keep their scheme
        self.assertIs(T.with_appearance("porcelain", T.SCHEMES["porcelain"], "light"), T.SCHEMES["porcelain"])

    def test_the_shell_palettes_and_the_terminal_follow(self):
        import json
        self.assertIn('dark: { bg: "#1c1c1e"', SRC)
        self.assertIn('light: { bg: "#edeff4"', SRC)
        self.assertRegex(SRC, r'options: \["light", "dark", "auto"\]')
        pal = json.loads((ROOT / "assets/terminal-palettes.json").read_text())
        self.assertEqual(pal["tahoe"][0], "#1e1e1e")
        self.assertEqual(pal["tahoe-light"][0], "#f2f2f7")


class RetroSurfaces(unittest.TestCase):
    """PRESETS 12-14: drawers, the Preferences window, the Task List, bevels and the retro icon styles."""

    def test_amiga_launcher_is_drawers_that_open_into_windows(self):
        b = bundle("DRAWERS")
        self.assertEqual((b["config.launcherStyle"], b["config.workbenchDrawers"]), ("workbench", "true"))
        text = (ROOT / "modules/launcher/DrawerWindows.qml").read_text()
        for word in ("onDoubleClicked", "by Icon", "by Name", "function close(", "zoomed"):    # a window per drawer, with close and zoom
            self.assertIn(word, text)
        self.assertIn("function openDrawer", (ROOT / "modules/launcher/Launcher.qml").read_text())

    def test_nextstep_control_is_a_preferences_window(self):
        self.assertEqual(bundle("SLAB WORKSPACE")["config.prefsPanes"], "true")
        text = (ROOT / "modules/sidebar/ControlPrefs.qml").read_text()
        for pane in ("Network", "Sound", "Display", "Power", "Session"):
            self.assertIn(f't: "{pane}"', text)
        self.assertIn("!Config.prefsPanes", (ROOT / "modules/sidebar/Sidebar.qml").read_text())    # the panel layout steps aside

    def test_task_list_is_wired_end_to_end(self):
        self.assertIn("taskList", (ROOT / "services/Ui.qml").read_text())
        self.assertIn('"ui:tasklist"', (ROOT / "services/Shortcuts.qml").read_text())
        self.assertIn("TaskList {}", (ROOT / "shell.qml").read_text())
        text = (ROOT / "modules/panels/TaskList.qml").read_text()
        for word in ("Switch To", "End Task", "Cancel", "Key_Delete"):
            self.assertIn(word, text)

    def test_bevels_are_named_per_preset_and_adjustable(self):
        for name, light, dark in (("SLAB WORKSPACE", "#8b8b93", "#0f0f11"), ("PROGMAN", "#ffffff", "#7d8282"), ("DRAWERS", "#ffffff", "#000000")):
            b = bundle(name)
            self.assertEqual((b["theme.bevelLight"], b["theme.bevelDark"]), (light, dark), name)
            self.assertEqual(b["config.bevelDepth"], "2", name)
        self.assertRegex(SRC, r'key: "bevelDepth", type: "int", min: 1, max: 4')
        bevel = (ROOT / "components/MotifBevel.qml").read_text()
        self.assertIn("Config.bevelDepth", bevel)
        self.assertIn("Theme.bevelLight", bevel)

    def test_pixel_icons_are_sixteen_colour_16_by_16(self):
        from PIL import Image
        vga = {(0, 0, 0), (255, 255, 255), (192, 192, 192), (128, 128, 128), (255, 255, 0), (128, 128, 0), (255, 0, 0), (128, 0, 0),
               (0, 0, 128), (0, 0, 255), (0, 128, 128), (0, 255, 255), (0, 128, 0), (0, 255, 0), (255, 0, 255)}
        files = sorted((ROOT / "assets/pixel-icons").glob("*.png"))
        self.assertGreaterEqual(len(files), 14)
        for f in files:
            with Image.open(f) as im:
                im = im.convert("RGBA")
                self.assertEqual(im.size, (16, 16), f.name)
                for r, g, b, a in (im.get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata()):
                    self.assertIn(a, (0, 255), f.name)                          # no soft edges
                    if a:
                        self.assertIn((r, g, b), vga, f.name)

    def test_apps_map_to_pixel_icons_by_name(self):
        import subprocess
        script = (ROOT / "components/pixelicons.js").read_text().replace(".pragma library\n", "") + (
            "\nconsole.log(JSON.stringify(['Alacritty Terminal','Firefox','Files','Mail','Spotify','Some Unknown Tool'].map(kind)))")
        try:
            r = subprocess.run(["node", "-e", script], capture_output=True, text=True, timeout=20)
        except OSError:
            self.skipTest("node is not installed")
        if r.returncode == 127:
            self.skipTest("node does not start: " + r.stderr.strip()[:120])
        self.assertEqual(r.stdout.strip(), '["terminal","globe","folder","mail","note",""]')

    def test_retro_icon_styles(self):
        self.assertEqual(bundle("SLAB WORKSPACE")["config.iconStyle"], "gray")
        self.assertEqual(bundle("PROGMAN")["config.iconStyle"], "pixel")
        self.assertEqual(bundle("DRAWERS")["config.iconStyle"], "pixel")
        self.assertIn('"pixel", "gray"', SRC)
        icon = (ROOT / "components/AppIcon.qml").read_text()
        self.assertIn("root.pixelStyle ? 16", icon)                        # the icon at 16 px, scaled up without smoothing
        self.assertIn("smooth: !root.pixelStyle", icon)

    def test_gray_layer_does_not_follow_the_image_status(self):
        # A change of output scale reloads the image while Qt walks the item tree: a layer bound to the status (or to
        # `tile`, which follows it) is torn down mid-walk and Qt aborts. labwc-smoke's scale rollback caught it on SLAB.
        icon = (ROOT / "components/AppIcon.qml").read_text()
        binding = re.search(r"^\s*layer\.enabled:\s*(.+)$", icon, re.M).group(1)
        for word in ("tile", "status", "refreshHidden"):
            self.assertNotIn(word, binding)


class PartsPages(unittest.TestCase):
    """PRESETS 0.15: eight slots, the PARTS and MY CHANGES pages, and the plugin installer."""

    def test_eight_slots_each_with_a_home_for_its_knobs(self):
        ids = re.findall(r'\{ id: "(\w+)", label: "([^"]+)", help', SRC)
        self.assertEqual([i for i, _ in ids], ["structure", "palette", "type", "motion", "ambience", "frame", "toolkit", "language"])
        for slot in ("palette", "type", "motion", "ambience", "frame", "toolkit", "language"):
            self.assertRegex(SRC, rf"\b{slot}: \[")

    def test_every_colour_knob_belongs_to_the_palette_and_every_font_knob_to_type(self):
        body = SRC[SRC.index("readonly property var slotKeys"):SRC.index("readonly property var slotByKey")]
        for key in re.findall(r'key: "(\w+)", type: "color"', SRC):
            if key in ("shadowColor", "glowColor", "auroraA", "auroraB", "tint", "glassTint", "aeroGlowTint"):
                continue
            self.assertIn(f'"theme.{key}"', body, key) if f'target: "theme", key: "{key}", type: "color"' in SRC else None
        for key in ("theme.font", "theme.fontDisplay", "theme.fontSmall", "theme.fontNormal", "theme.fontLarge", "theme.fontClock"):
            self.assertIn(f'"{key}"', body[body.index("type:"):body.index("motion:")])

    def test_slot_helpers_do_not_trigger_the_recolouring_hooks(self):
        self.assertIn('slotSkip: ["config.appearance", "config.phosphor"]', SRC)      # they would overwrite the palette just applied

    def test_pages_exist_and_are_reachable(self):
        for page in ("PartsPage", "ChangesPage"):
            self.assertTrue((ROOT / f"modules/settings/{page}.qml").exists(), page)
        panel = (ROOT / "modules/panels/SettingsPanel.qml").read_text()
        nav = (ROOT / "modules/settings/settingsPages.js").read_text()
        self.assertIn('groups: ["PRESETS", "PARTS", "MY CHANGES"]', nav)        # the sidebar's first category
        self.assertIn("PartsPage {", panel)
        self.assertIn("ChangesPage {", panel)

    def test_my_changes_has_the_four_resets_and_the_json_file(self):
        text = (ROOT / "modules/settings/ChangesPage.qml").read_text()
        for label in ("Reset all to", "Export", "Import", "Save as my preset", "Reset"):
            self.assertIn(label, text)
        self.assertIn("revish-changes", SRC)

    def test_the_installer_reports_and_never_uses_sudo(self):
        import subprocess
        script = ROOT / "scripts/install-plugins.sh"
        text = script.read_text()
        self.assertNotIn("sudo", text.replace("never uses sudo", ""))
        self.assertEqual(subprocess.run(["sh", "-n", str(script)]).returncode, 0)
        out = subprocess.run(["sh", str(script)], capture_output=True, text=True, timeout=60).stdout
        self.assertIn("Hyprland", out)
        self.assertIn("Wayfire", out)


if __name__ == "__main__":
    unittest.main()
