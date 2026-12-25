"""A whole desktop (PRESETS D28, 2026-12-04): the six presets up front, each with a desktop picture of its own; a session
screen (Super+Escape) for lock, sleep, log out, restart and shut down; and your events from local calendars in the clock's
calendar and in CONTROL."""
import datetime as dt
import json
import re
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADS = ["standard", "vesper", "porcelain", "sky-glass", "halcyon", "ghost", "redline", "slab-workspace", "looking-glass", "attache"]


def read(path):
    return (ROOT / path).read_text()


class PresetPictures(unittest.TestCase):
    def test_every_head_has_its_own_picture(self):
        seen = set()
        for pid in HEADS:
            v = json.loads(read(f"presets/{pid}.json"))["values"]
            wall = v.get("config.presetWallpaper", "")
            self.assertTrue(wall, pid)
            self.assertTrue((ROOT / "assets/wallpapers" / wall).is_file(), wall)
            seen.add(wall)
        self.assertEqual(len(seen), len(HEADS))                            # a picture of its own for each

    def test_the_generator_draws_every_picture_a_preset_names(self):
        # tools/assets/assets.cpp's WALLPAPERS list (zoria-assets wallpapers); tests/test_assets.py checks the drawing
        src = read("tools/assets/assets.cpp")
        table = src[src.index("WALLPAPERS = {"):src.index("};", src.index("WALLPAPERS = {"))]
        drawn = set(re.findall(r'\{"([a-z0-9-]+\.png)", \w+\}', table))
        for stem in re.findall(r'add\("([a-z0-9-]+)", ', read("tools/assets/scenes.hpp")):   # the pixel-art scenes, two each
            drawn |= {stem + ".png", stem + "-quiet.png"}
        self.assertEqual(drawn, {p.name for p in (ROOT / "assets/wallpapers").glob("*.png")})
        for f in (ROOT / "presets").glob("*.json"):
            d = json.loads(f.read_text())
            if isinstance(d, dict) and d["values"].get("config.presetWallpaper"):
                self.assertIn(d["values"]["config.presetWallpaper"], drawn, f.name)

    def test_your_own_wallpaper_wins_and_can_be_undone(self):
        w = read("services/Wallpaper.qml")
        self.assertIn("readonly property string shown: presetPicture !== \"\" && (Config.wallpaperFromPreset || current === \"\") ? presetPicture : current", w)
        self.assertIn("if (Config.wallpaperFromPreset) usePresetPicture(false)", w)
        self.assertRegex(read("services/Settings.qml"), r'key: "wallpaperFromPreset", type: "bool".*noPreset: true')
        self.assertIn("source: Wallpaper.shown ?", read("shell.qml"))

    def test_the_gallery_puts_six_first(self):
        g = read("modules/settings/PresetGallery.qml")
        self.assertIn("property bool showVariants: false", g)
        self.assertIn('Quickshell.shellPath("assets/wallpapers/" + wall)', g)   # the cards show the pictures


class SessionScreen(unittest.TestCase):
    def test_wired(self):
        self.assertIn(["Meta+Escape", ["qs", "ui:session"]], json.loads(read("assets/keys.json"))["keys"])
        self.assertIn('case "session": Ui.toggleSession(); break', read("services/Shortcuts.qml"))
        self.assertIn("PanelLoader { wanted: Ui.session;", read("shell.qml"))
        s = read("modules/osd/SessionScreen.qml")
        for key in ("lock", "sleep", "logout", "restart", "poweroff"):
            self.assertIn(f'key: "{key}"', s)

    def test_what_cannot_be_undone_asks_twice(self):
        s = read("modules/osd/SessionScreen.qml")
        self.assertIn('{ key: "lock", label: "Lock", glyph: Theme.gLock, letter: "L", sure: false }', s)
        for key in ("logout", "restart", "poweroff"):
            self.assertRegex(s, rf'key: "{key}".*sure: true')
        self.assertIn("if (c.sure && armed !== c.key) { armed = c.key; disarm.restart(); return }", s)


class Motion(unittest.TestCase):
    """Surfaces glide in and out (components/Reveal.qml) in the preset's motion family; the retro ones cut."""

    def test_reveal_follows_the_motion_family(self):
        r = read("components/Reveal.qml")
        self.assertIn('readonly property bool still: Config.motionStyle === "none" || Config.motionDuration <= 0', r)
        self.assertIn("readonly property bool shown: open || progress > 0.001", r)          # mapped while it leaves
        self.assertIn("Config.reducedMotion ? 0 :", r)                                     # reduced motion: a fade only

    def test_the_surfaces_use_it(self):
        self.assertIn("visible: rev.shown && !Config.prefsPanes", read("modules/sidebar/Sidebar.qml"))
        self.assertIn("visible: rev.shown", read("modules/launcher/Launcher.qml"))
        self.assertIn("visible: rev.shown", read("modules/osd/SessionScreen.qml"))
        self.assertIn("visible: rev.shown", read("modules/osd/Osd.qml"))
        self.assertIn("enter.restart()", read("modules/bar/BarPopup.qml"))
        self.assertIn("enterAnim.start()", read("modules/notifications/NotificationCard.qml"))
        self.assertIn("enter.restart()", read("modules/panels/FloatingPanel.qml"))


class EverythingMenu(unittest.TestCase):
    def test_wired(self):
        self.assertIn(["Meta+Alt+Space", ["qs", "ui:menu"]], json.loads(read("assets/keys.json"))["keys"])
        self.assertIn('case "menu": Ui.toggleMenu(); break', read("services/Shortcuts.qml"))
        self.assertIn("PanelLoader { wanted: Ui.menu;", read("shell.qml"))

    def test_the_tree(self):
        m = read("modules/launcher/EverythingMenu.qml")
        for top in ("Apps", "Look", "Capture", "Toggles", "Setup", "System", "Learn"):
            self.assertIn(f'label: "{top}"', m)
        self.assertIn("Settings.families.map(f =>", m)                               # the six presets
        self.assertIn("Component.onCompleted: if (Ui.menu) opened()", m)               # focus on the first open


class WayfireEffects(unittest.TestCase):
    """The standard desktop effects on Wayfire, as KDE and Windows have them (2026-12-04, the user: "no wobble"): windows
    grow in and out (zoom), are squeezed into the panel when minimised, cross-fade when maximised; soft shadows from the
    frames; never wobbly windows, also not from the user's own older [core] list."""

    def setUp(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import tokens
        import wayfire
        self.T, self.W = tokens, wayfire

    def test_standard_effects(self):
        text, _ = self.W.render(self.T.tokens("STANDARD"))
        for line in ("open_animation = zoom", "close_animation = zoom", "minimize_animation = squeezimize", "type = crossfade"):
            self.assertIn(line, text)
        self.assertIn("circle", text)
        self.assertNotIn("wobbly", text.split("[core]")[1].split("\n[")[0])
        slab, _ = self.W.render(self.T.tokens("SLAB WORKSPACE"))
        self.assertIn("open_animation = none", slab)                       # the retro ones never moved

    def test_soft_shadow_from_the_frames(self):
        conf = self.W.deco_conf(self.T.tokens("STANDARD"))
        self.assertIn("shadow_blur = 22", conf)
        self.assertNotIn("shadow_blur", self.W.deco_conf(self.T.tokens("MAXIMALIST")))   # a crisp HUD has none
        self.assertIn('look.num("shadow_blur", 0)', read("integrations/wayfire/zoria-deco/zoria-deco.cpp"))

    def test_the_users_old_wobbly_and_stock_frames_are_left_out(self):
        text, _ = self.W.render(self.T.tokens("STANDARD"), deco="/x/zoria-deco.so")
        with tempfile.TemporaryDirectory() as tmp:
            ini = Path(tmp) / "wayfire.ini"
            ini.write_text("[core]\nplugins = autostart decoration wobbly cube expo\n\n[wobbly]\nfriction = 3.0\n")
            self.W.install(text, ini, keep_user_plugins=True)
            line = [l for l in ini.read_text().split(self.W.BEGIN)[1].splitlines() if l.startswith("plugins = ")][0].split()
            self.assertNotIn("wobbly", line)
            self.assertNotIn("decoration", line)                            # zoria-deco draws the frames
            self.assertIn("cube", line)                                    # the rest of theirs stays
            self.assertIn("[wobbly]", ini.read_text())                     # their own lines are never edited


class ConsoleAndIdle(unittest.TestCase):
    def test_the_console_is_wired_and_keeps_its_shell(self):
        self.assertIn(["Meta+grave", ["qs", "ui:console"]], json.loads(read("assets/keys.json"))["keys"])
        self.assertIn('case "console": Ui.toggleConsole(); break', read("services/Shortcuts.qml"))
        self.assertIn("PanelLoader { wanted: Ui.dropConsole; sticky: true; Console {} }", read("shell.qml"))
        c = read("modules/osd/Console.qml")
        self.assertIn('Reveal { id: rev; anchors.fill: parent; open: Ui.dropConsole; edge: "top"', c)
        self.assertNotIn("Key_Escape", c)                                  # Esc belongs to the programs inside

    def test_no_declared_type_needs_the_optional_terminal(self):
        """A type that imports a module that is not there stops the whole shell: such a file is only ever loaded by its name."""
        files = {p: p.read_text() for d in ("modules", "components", "services", "config") for p in (ROOT / d).rglob("*.qml")}
        files.update({ROOT / n: read(n) for n in ("shell.qml", "app.qml")})
        needy = [p for p, text in files.items() if re.search(r"^import QMLTermWidget\b", text, re.M)]
        self.assertGreaterEqual(len(needy), 3)
        for p in needy:
            users = [str(q.relative_to(ROOT)) for q, text in files.items() if q != p and re.search(rf"^[^/\n]*(?<![\w.\"]){p.stem}\s*\{{", text, re.M)]
            self.assertEqual(users, [], f"{p.name} is declared there; load it with source: instead")

    def test_screens_go_dark_after_inactivity(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        from desktop_settings import idle_policy
        self.assertEqual(idle_policy({})["screen_off_seconds"], 15 * 60)
        self.assertEqual(idle_policy({"screenOff": 0})["screen_off_seconds"], 0)
        script = read("scripts/screen-power.sh")
        self.assertIn("exec wlopm \"--$1\" '*'", script)
        out = subprocess.run(["sh", str(ROOT / "scripts/screen-power.sh"), "sideways"], capture_output=True, text=True)
        self.assertEqual(out.returncode, 2)                                # only off and on


class Agenda(unittest.TestCase):
    def run_tool(self, *args):
        out = subprocess.run([str(ROOT / "bin/zoria-helper"), "agenda", *args], capture_output=True, text=True, timeout=60)
        self.assertEqual(out.returncode, 0, out.stderr)
        return json.loads(out.stdout)

    def setUp(self):
        subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True)

    def test_reads_files_and_folders(self):
        t = dt.date.today()
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "work").mkdir()
            (tmp / "home.ics").write_text(
                "BEGIN:VCALENDAR\nVERSION:2.0\nPRODID:-//t//EN\nX-WR-CALNAME:Home\n"
                f"BEGIN:VEVENT\nUID:1\nSUMMARY:Birthday\nDTSTART;VALUE=DATE:{t:%Y%m%d}\nDTEND;VALUE=DATE:{t + dt.timedelta(days=1):%Y%m%d}\nEND:VEVENT\n"
                f"BEGIN:VEVENT\nUID:2\nSUMMARY:Gone\nSTATUS:CANCELLED\nDTSTART:{t:%Y%m%d}T120000Z\nDTEND:{t:%Y%m%d}T130000Z\nEND:VEVENT\n"
                "END:VCALENDAR\n")
            (tmp / "work/standup.ics").write_text(
                "BEGIN:VCALENDAR\nVERSION:2.0\nPRODID:-//t//EN\n"
                f"BEGIN:VEVENT\nUID:3\nSUMMARY:Stand-up\nDTSTART:{t:%Y%m%d}T090000\nDTEND:{t:%Y%m%d}T091500\nRRULE:FREQ=WEEKLY;COUNT=3\nEND:VEVENT\n"
                "END:VCALENDAR\n")
            (tmp / "notes.txt").write_text("not a calendar")
            d = self.run_tool(str(tmp / "home.ics"), str(tmp / "work"), str(tmp / "missing"))
            self.assertEqual(d["sources"], 2)
            titles = [e["title"] for e in d["events"]]
            self.assertIn("Birthday", titles)
            self.assertNotIn("Gone", titles)                                # cancelled events are left out
            home = next(e for e in d["events"] if e["title"] == "Birthday")
            self.assertTrue(home["allDay"])
            self.assertEqual(home["calendar"], "Home")
            self.assertEqual(titles.count("Stand-up"), 3)                  # a weekly event, expanded

    def test_nothing_to_read(self):
        self.assertEqual(self.run_tool("/nonexistent")["events"], [])

    def test_in_the_calendar_and_control(self):
        self.assertIn("Agenda.busy(modelData)", read("modules/bar/CalendarPopup.qml"))
        self.assertIn('Layout.row: 1 + ControlLayout.row("agenda") * 10', read("modules/sidebar/Sidebar.qml"))
        layout = read("services/ControlLayout.qml")
        self.assertIn('{ key: "agenda", label: "UP NEXT" },', layout)
        self.assertIn("merged.splice(Math.min(i, merged.length), 0,", layout)   # a new section lands in its place
        self.assertRegex(read("services/Settings.qml"), r'key: "calendarSources", type: "string".*noPreset: true')


if __name__ == "__main__":
    unittest.main()
