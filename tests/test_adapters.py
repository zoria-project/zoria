import importlib.util
import os
import pwd
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# The suite may run inside a real ZORIA session, whose XDG_CONFIG_HOME is the private profile and whose
# ZORIA_BASE_CONFIG_HOME is the user's ~/.config. Nothing here may fall back to either: both point at a scratch directory.
_SCRATCH = tempfile.mkdtemp(prefix="zoria-tests-")
os.environ["XDG_CONFIG_HOME"] = _SCRATCH
os.environ["XDG_DATA_HOME"] = _SCRATCH + "/data"            # theme-apply.sh keeps KDE's scheme there: never in ~/.local/share
os.environ.pop("ZORIA_BASE_CONFIG_HOME", None)
os.environ.pop("ZORIA_COMPOSITOR", None)
os.environ["ZORIA_HYPR_PLUGINS"] = _SCRATCH + "/no-plugins"       # plugins built on this machine do not change what the tests render
sys.path.insert(0, str(ROOT / "tests/shim"))
import hyprland, wayfire, keys  # noqa: E402
from tokens import tokens, PRESETS  # noqa: E402


class TokenTests(unittest.TestCase):
    def test_every_preset_renders_on_both_compositors(self):
        for name in PRESETS:
            t = tokens(name)
            for mod in (hyprland, wayfire):
                text, log = mod.render(t, [], ROOT)
                self.assertTrue(text.strip())

    def test_a_presets_full_name_is_the_preset(self):
        for name in ("zoria-standard", "ZORIA CIRRUS"):
            self.assertEqual(tokens(name), tokens(name[6:]), name)

    def test_unknown_preset(self):
        with self.assertRaises(KeyError):
            tokens("nope")


class HyprlandTests(unittest.TestCase):
    def test_graphite_tokens(self):
        text, log = hyprland.render(tokens("graphite-flow"), [], ROOT)
        self.assertIn("rounding = 12", text)
        self.assertIn("gaps_out = 10", text)
        self.assertIn("rgba(2dd4bfb3)", text)
        self.assertIn("bind = SUPER, space, exec, qs -p", text)
        self.assertIn("bind = SUPER SHIFT, 3, movetoworkspace, 3", text)

    def test_blackout_has_no_shadow_or_blur(self):
        text, _ = hyprland.render(tokens("blackout"), [], ROOT)
        self.assertIn("rounding = 0", text)
        self.assertRegex(text, r"shadow \{\s+enabled = false")

    def test_user_binding_overrides_default(self):
        text, _ = hyprland.render(tokens("terminal"), [{"key": "Meta+Return", "action": "cmd:foot"}], ROOT)
        self.assertIn("with-profile.sh foot", text)                       # started inside the private profile
        self.assertIn("bind = SUPER, Return, exec, sh ", text)
        self.assertNotRegex(text, r"SUPER, Return, exec, .*alacritty")


    def test_the_speaking_key_is_held_on_every_compositor(self):
        import os, subprocess                                               # Super+M down: listen, up: write it down (services/Voice.qml)
        h, _ = hyprland.render(tokens("terminal"), [], ROOT)
        self.assertRegex(h, r"bind = SUPER, [mM], exec, .* voice-on")
        self.assertRegex(h, r"bindr = SUPER, [mM], exec, .* voice-off")
        w, _ = wayfire.render(tokens("terminal"), [], ROOT)
        self.assertRegex(w, r"(?m)^command_voice_on = .* voice-on$")
        self.assertRegex(w, r"(?m)^release_binding_voice_off = <super> KEY_M$")
        mine, _ = wayfire.render(tokens("terminal"), [{"key": "Meta+J", "action": "voice"}], ROOT)      # a key of your own is held too
        self.assertRegex(mine, r"(?m)^release_binding_voice_off = <super> KEY_M$")
        self.assertRegex(mine, r"(?m)^release_binding_voice_2_off = <super> KEY_J$")
        self.assertRegex(mine, r"(?m)^command_voice_2_off = .* voice-off$")
        with tempfile.TemporaryDirectory() as home:
            out = subprocess.run([str(ROOT / "bin/zoria-helper"), "type"], input="x", text=True,
                                 env={**{k: v for k, v in os.environ.items() if k != "WAYLAND_DISPLAY"}, "XDG_RUNTIME_DIR": home})
        self.assertEqual(out.returncode, 1)                                # no compositor: it says so, and types nowhere


class WayfireTests(unittest.TestCase):
    def test_colours_are_float_rgba(self):
        text, _ = wayfire.render(tokens("terminal"), [], ROOT)
        self.assertIn("active_color = 0.2039 0.8863 0.8863 1.0000", text)

    def test_tiled_presets_load_simple_tile(self):
        text, _ = wayfire.render(tokens("blackout"), [], ROOT)
        self.assertIn("simple-tile", text.split("plugins =")[1].split("\n")[0])
        text, _ = wayfire.render(tokens("graphite-flow"), [], ROOT)
        self.assertNotIn("simple-tile", text)
        text, _ = wayfire.render(tokens("redline"), [], ROOT)          # REDLINE tiles by default (the user, 2026-12-17)
        self.assertIn("simple-tile", text.split("plugins =")[1].split("\n")[0])

    def test_abi_fragile_plugins_are_opt_in(self):
        text, log = wayfire.render(tokens("graphite-flow"), [], ROOT)
        self.assertNotIn("winshadows", text)
        self.assertTrue(any("winshadows" in l for l in log))
        text, _ = wayfire.render(tokens("graphite-flow"), [], ROOT, extra_plugins=("winshadows",))
        self.assertIn("[winshadows]", text)

    def test_sandboxes(self):
        text, _ = wayfire.render(tokens("terminal"), [], ROOT)
        plugins = text.split("plugins = ")[1].split("\n")[0].split()
        self.assertIn("security-context-v1", plugins)
        self.assertIn("ext_data_control_manager_v1", text.split("privileged_protocols = ")[1].split("\n")[0].split(","))

    def test_no_duplicate_sections(self):
        text, _ = wayfire.render(tokens("terminal"), [], ROOT)
        sections = [l for l in text.splitlines() if l.startswith("[")]
        self.assertEqual(len(sections), len(set(sections)))

    def test_install_preserves_user_lines_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "wayfire.ini"
            path.write_text("[input]\nxkb_layout = pl\n[core]\nvwidth = 2\n")
            text, _ = wayfire.render(tokens("terminal"), [], ROOT)
            conflicts = wayfire.install(text, path)
            self.assertEqual(conflicts, ["core", "input"])     # the block sets mouse_accel_profile; xkb_layout stays theirs
            first = path.read_text()
            self.assertTrue(first.startswith("[input]\nxkb_layout = pl\n[core]\nvwidth = 2\n"))
            text2, _ = wayfire.render(tokens("blackout"), [], ROOT)
            wayfire.install(text2, path)
            second = path.read_text()
            self.assertEqual(second.count(wayfire.BEGIN), 1)
            self.assertIn("xkb_layout = pl", second)
            self.assertIn("border_size = 1", second)

    def test_default_keys_cover_contract(self):
        names = {k for k, _ in keys.DEFAULT_KEYS}
        for k in ("Meta+Space", "Meta+Return", "Meta+Q", "Meta+L", "Meta+comma", "Meta+slash", "Meta+9", "Meta+Shift+9"):
            self.assertIn(k, names)


    def test_super_f_keys_reach_the_key_bar(self):
        names = {k for k, _ in keys.DEFAULT_KEYS}
        for n in range(1, 11):
            self.assertIn(f"Meta+F{n}", names)
        self.assertNotIn("F3", names)                       # a bare F-key belongs to the focused app
        self.assertIn("Ctrl+Escape", names)                 # the Task List
        import apply
        hypr = apply.apply("hyprland", "terminal", dry_run=True)[0]
        wf = apply.apply("wayfire", "terminal", dry_run=True)[0]
        self.assertIn("bind = SUPER, F10, exec,", hypr)
        self.assertIn("fkey:10", wf)
        self.assertIn("<super> KEY_F10", wf)
        self.assertIn("bind = CTRL, Escape, exec,", hypr)
        self.assertIn("<ctrl> KEY_ESC", wf)


class PartsSources(unittest.TestCase):
    """PRESETS 0.15: the Native frame and Toolkit slots can come from another preset than the one applied."""

    def setUp(self):
        import tempfile
        self.tmp = tempfile.TemporaryDirectory()
        self.home = Path(self.tmp.name)
        os.environ["ZORIA_BASE_CONFIG_HOME"] = str(self.home)
        os.environ.pop("HYPRLAND_INSTANCE_SIGNATURE", None)          # never reload a real compositor
        import apply
        self.apply = apply
        (self.home / "zoria").mkdir()
        (self.home / "zoria/preset").write_text("porcelain\n")

    def tearDown(self):
        os.environ.pop("ZORIA_BASE_CONFIG_HOME", None)
        self.tmp.cleanup()

    def frame_text(self):
        return (self.home / "hypr/zoria.conf").read_text()

    def test_frame_follows_the_preset_until_a_source_is_chosen(self):
        self.apply.live("hyprland", "refresh", "")
        self.assertIn("rounding = 22", self.frame_text())                 # PORCELAIN's own frame
        self.apply.main(["source", "frame", "SLAB WORKSPACE"])
        os.environ["ZORIA_COMPOSITOR"] = "hyprland"
        self.apply.live("hyprland", "refresh", "")
        self.assertIn("rounding = 0", self.frame_text())                  # the frame of the other preset
        self.assertIn("border_size = 2", self.frame_text())
        look = self.home / "zoria/profiles/native"                       # Hyprland's toolkit files live in the private profile
        self.assertTrue((look / "gtk-3.0/gtk.css").exists())              # the toolkit still follows the applied preset
        self.assertFalse((self.home / "gtk-3.0/gtk.css").exists())        # and never in the global files KDE reads
        self.assertIn("ZORIA PORCELAIN", " ".join(p.name for p in (look / "qt6ct/colors").iterdir()).upper().replace("ZORIA-PORCELAIN", "ZORIA PORCELAIN"))
        os.environ.pop("ZORIA_COMPOSITOR", None)

    def test_the_toolkit_source_is_independent_of_the_frame(self):
        self.apply.main(["source", "toolkit", "SLAB WORKSPACE"])
        self.apply.live("hyprland", "refresh", "")
        self.assertIn("rounding = 22", self.frame_text())                 # the frame is still PORCELAIN's
        self.assertTrue((self.home / "zoria/profiles/native/qt6ct/colors/zoria-slab-workspace.conf").exists())

    def test_choosing_a_whole_preset_puts_the_slots_back(self):
        self.apply.main(["source", "frame", "SLAB WORKSPACE"])
        self.assertEqual(self.apply.options().get("frame"), "SLAB WORKSPACE")
        self.apply.live("hyprland", "theme", "midnight")
        self.assertNotIn("frame", self.apply.options())

    def test_an_empty_source_means_follow_the_preset(self):
        self.apply.main(["source", "frame", "SLAB WORKSPACE"])
        self.apply.main(["source", "frame", ""])
        self.assertNotIn("frame", self.apply.options())

    def test_hyprland_loads_the_optional_plugins_when_it_starts(self):
        from hyprland import render
        out = render(self.apply.with_options(self.apply.tokens("midnight")), None, ROOT, autostart=True)[0]
        import shutil
        if shutil.which("hyprpm"):                                        # hyprpm's own plugins, when hyprpm is there
            self.assertIn("exec-once = hyprpm reload -n", out)
        else:
            self.assertNotIn("hyprpm", out)
        self.assertNotIn("hyprpm", render(self.apply.tokens("midnight"), None, ROOT, autostart=False)[0])


class HyprlandLuaSession(unittest.TestCase):
    """Hyprland 0.57 reads only Lua: the ZORIA session gets hypr/zoria-session.lua (render_lua), and every preset's file must
    load. A plugin built for another Hyprland is refused at load; nothing after it may depend on it having loaded."""

    def test_the_lua_file_says_what_the_hyprlang_one_says(self):
        scrolling = hyprland.render_lua(dict(tokens("standard"), **{"win.default": "scrolling", "scroll": {"column": 0.5}}), None, ROOT, autostart=False)[0]
        self.assertIn("scrolling = { column_width = 0.5", scrolling)
        self.assertIn("misc = { disable_hyprland_logo = true", scrolling)
        # no look names a desktop animation of its own any more: the token is given by hand, as the scrolling one is
        column = dict(tokens("nextstep"), **{"anim.workspace": "slidevert"})
        self.assertIn("animation = workspaces, 1, 4, re1, slidevert", hyprland.render(column, [], ROOT)[0])
        self.assertRegex(hyprland.render_lua(column, None, ROOT, autostart=False)[0], r'hl.animation\(\{ leaf = "workspaces", enabled = true, speed = 4, bezier = "re1", style = "slidevert"')
        std = hyprland.render_lua(tokens("standard"), None, ROOT, autostart=False)[0]
        self.assertIn("offset = { 0, 6 }", std)                                                    # the shadow's offset

    def test_the_session_file_loads_the_extra_file_and_every_preset_verifies(self):
        import shutil
        with tempfile.TemporaryDirectory() as tmp:
            plugins = Path(tmp) / "plugins"
            plugins.mkdir()
            for name in ("hyprbars.so", "borders-plus-plus.so"):                # not loadable, like one for another build
                (plugins / name).write_bytes(b"")
            old = os.environ.get("ZORIA_HYPR_PLUGINS")
            os.environ["ZORIA_HYPR_PLUGINS"] = str(plugins)
            try:
                path = hyprland.install_session_lua(hyprland.render_lua(tokens("standard"), None, ROOT)[0], Path(tmp) / "hypr")
                text = path.read_text()
                self.assertIn('hl.monitor({ output = "", mode = "preferred"', text)
                self.assertIn(str(Path(tmp) / "zoria/hypr-extra.lua"), text)
                if not shutil.which("Hyprland") or not hyprland.lua_only():
                    self.skipTest("needs Hyprland 0.57 or newer")
                for preset in sorted(PRESETS):
                    target = hyprland.install_session_lua(hyprland.render_lua(tokens(preset), None, ROOT)[0], Path(tmp) / preset / "hypr")
                    r = subprocess.run(["Hyprland", "--verify-config", "-c", str(target)], capture_output=True, text=True, timeout=30)
                    self.assertTrue((r.stdout + r.stderr).rstrip().endswith("config ok"), preset + ": " + (r.stdout + r.stderr)[-300:])
            finally:
                if old is None:
                    os.environ.pop("ZORIA_HYPR_PLUGINS", None)
                else:
                    os.environ["ZORIA_HYPR_PLUGINS"] = old


class SessionKeyboard(unittest.TestCase):
    """The ZORIA sessions read none of the user's files: with nothing set on the INPUT page their keyboard is the
    machine's (localectl), not Hyprland's or Wayfire's built-in US. The part added to the user's own files sets none."""

    def test_the_machines_layout_is_read_and_the_input_page_wins(self):
        import keys
        with tempfile.TemporaryDirectory() as tmp:
            conf = Path(tmp) / "00-keyboard.conf"
            conf.write_text('Section "InputClass"\n        Option "XkbLayout" "pl,us"\n        Option "XkbVariant" ","\nEndSection\n')
            system = keys.system_keyboard(conf)
            self.assertEqual(system, {"layouts": "pl,us", "variants": ",", "switchKey": "grp:alt_shift_toggle"})
            self.assertEqual(keys.system_keyboard(Path(tmp) / "missing"), {})
        self.assertEqual(keys.session_input({}, system)["layouts"], "pl,us")
        self.assertEqual(keys.session_input({"layouts": "de"}, system), {"layouts": "de"})               # the page's own
        self.assertEqual(keys.session_input({"repeatRate": 30}, system)["repeatRate"], 30)               # merged, page first
        self.assertIn('kb_layout = "pl,us"', hyprland.render_lua(dict(tokens("standard"), **{"input.user": keys.session_input({}, system)}), None, ROOT)[0])


class PaletteTests(unittest.TestCase):
    """Colours from a colour pack or the wallpaper: the shell sends them (Themes.push) and GTK, Qt, the frame, the lock
    screen and the prompts take them in place of the preset's; applying a whole preset brings the preset's back."""
    PAL = {"bg": "#ff101820", "bgAlt": "#182028", "bgRaised": "#202830", "surface": "#141c24", "fg": "#E8E0D0",
           "fgDim": "#A09888", "line": "#506070", "lineDim": "#303840", "accent": "#D07040", "onAccent": "#101010"}

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.home = Path(self.tmp.name)
        os.environ["ZORIA_BASE_CONFIG_HOME"] = str(self.home)
        os.environ.pop("HYPRLAND_INSTANCE_SIGNATURE", None)
        import apply, tokens as tk
        self.apply, self.tk = apply, tk

    def tearDown(self):
        self.tk.use_palette(None)
        os.environ.pop("ZORIA_BASE_CONFIG_HOME", None)
        self.tmp.cleanup()

    def test_app_presets_survive_desktop_changes_and_reset_independently(self):
        from unittest.mock import patch
        profile = self.home / "zoria/profiles/native"
        qt = profile / "kdeglobals"
        gtk = profile / "gtk-4.0/gtk.css"
        with patch.dict(os.environ, ZORIA_TEST="1", XDG_DATA_HOME=str(self.home/"data"), ZORIA_COMPOSITOR="wayfire"):
            self.assertEqual(self.apply.main(["app-presets", "VESPER", "PORCELAIN"]), 0)
            original = (qt.read_text(), gtk.read_text())
            self.assertIn("zoria-vesper.conf", (profile/"qt6ct/qt6ct.conf").read_text())
            self.assertEqual(gtk.read_text(), (profile/"gtk-3.0/gtk.css").read_text())
            self.assertFalse((profile/"zed").exists())
            self.apply.live("wayfire", "theme", "standard", self.tk.clean_palette(self.PAL))
            subprocess.run(["sh", ROOT/"scripts/theme-apply.sh", "--keep-qt", "--bg", "#101820", "--fg", "#ffffff", "--accent", "#d07040"], check=True)
            self.assertEqual(original, (qt.read_text(), gtk.read_text()))
            self.assertEqual(self.apply.main(["app-presets", "", "PORCELAIN"]), 0)
            self.assertIn("208,112,64", qt.read_text())
            self.assertEqual(original[1], gtk.read_text())
            self.assertEqual(self.apply.main(["app-presets", "", ""]), 0)
            self.assertIn("#d07040", gtk.read_text().lower())
            self.assertNotIn("gtkPreset", self.apply.options())
            self.assertNotIn("qtPreset", self.apply.options())

    def test_all_builtin_app_presets(self):
        import json
        from unittest.mock import patch
        with patch.dict(os.environ, ZORIA_TEST="1", XDG_DATA_HOME=str(self.home/"data")):
            for slug in json.loads((ROOT/"presets/index.json").read_text()):
                name = json.loads((ROOT/"presets"/(slug+".json")).read_text())["name"]
                with self.subTest(preset=name):
                    self.assertEqual(self.apply.main(["app-presets", name, name]), 0)

    def test_a_palette_needs_its_three_roles_and_drops_the_alpha_qml_writes(self):
        self.assertIsNone(self.tk.clean_palette({"bg": "#000000", "fg": "#ffffff"}))
        self.assertEqual(self.tk.clean_palette(self.PAL)["bg"], "#101820")             # #AARRGGBB -> #RRGGBB
        self.assertNotIn("junk", self.tk.clean_palette(dict(self.PAL, junk="red")))

    def test_the_toolkit_scheme_follows_the_palette_and_comes_back_without_it(self):
        own = dict(self.tk.scheme("porcelain")[1])
        self.tk.use_palette(self.PAL)
        sc = self.tk.scheme("porcelain")[1]
        self.assertEqual((sc["window"], sc["base"], sc["text"], sc["highlight"]), ("#141C24", "#101820", "#E8E0D0", "#D07040"))
        self.assertTrue(sc["dark"])
        self.assertEqual(sc["radius"], own["radius"])                                  # the shapes stay the preset's
        self.assertIs(self.tk.with_appearance("porcelain", sc, "dark"), sc)             # PORCELAIN dark does not undo it
        self.tk.use_palette(None)
        self.assertEqual(self.tk.scheme("porcelain")[1], own)

    def test_a_theme_with_a_palette_reaches_gtk_qt_the_frame_lock_and_prompts(self):
        import json
        self.apply.main(["theme", "standard", "--palette", json.dumps(self.PAL)])        # without ZORIA_COMPOSITOR: nothing
        self.assertNotIn("palette", self.apply.options())
        self.apply.live("hyprland", "theme", "standard", self.tk.clean_palette(self.PAL))
        look = self.home / "zoria/profiles/native"
        self.assertIn("#d07040", (look / "gtk-3.0/gtk.css").read_text().lower())
        self.assertIn("ffd07040", next((look / "qt6ct/colors").iterdir()).read_text().lower())
        self.assertIn("d07040", (self.home / "hypr/zoria.conf").read_text().lower())       # the focused window's border
        self.assertIn("d07040", (self.home / "zoria/hyprlock.conf").read_text().lower())
        self.assertEqual(self.apply.options()["palette"]["accent"], "#D07040")
        self.apply.live("hyprland", "theme", "standard")                                 # a whole preset again
        self.assertNotIn("palette", self.apply.options())
        self.assertNotIn("#d07040", (look / "gtk-3.0/gtk.css").read_text().lower())


class LyLooks(unittest.TestCase):
    """The Ly login look of the retro preset: only look keys change, and everything stays inside Ly's own key set."""

    RETRO = ("slab-workspace",)

    def setUp(self):
        import ly
        self.ly = ly

    def test_every_retro_preset_has_a_look(self):
        for name in self.RETRO:
            self.assertTrue(self.ly.keys(name), name)
        self.assertEqual(self.ly.keys("graphite-flow"), {})           # a preset without a login look changes nothing

    def test_colours_follow_the_preset_and_are_ly_colours(self):
        k = self.ly.keys("slab-workspace")
        self.assertEqual((k["bg"], k["fg"], k["border_fg"]), ("0x001B1B1E", "0x00D7D7DC", "0x008F7BFF"))
        for name in self.RETRO:
            for key in ("bg", "fg", "border_fg", "error_fg"):
                self.assertRegex(self.ly.keys(name)[key], r"^0x[0-9A-F]{8}$", f"{name} {key}")

    def test_old_names_resolve(self):
        self.assertEqual(self.ly.keys("NEXTSTEP"), self.ly.keys("SLAB WORKSPACE"))
        self.assertEqual(self.ly.keys("nextstep"), self.ly.keys("slab-workspace"))

    def test_the_look_has_its_own_words_for_name_and_password(self):
        text = self.ly.lang("slab-workspace", base="login = login\npassword = password\nshutdown = shutdown\n")
        self.assertIn("login = Name:", text)
        self.assertIn("password = Password:", text)
        self.assertIn("shutdown = shutdown", text)                    # the other words are the stock ones

    def test_full_config_is_complete_and_has_every_key_once(self):
        import re
        example = Path("/etc/ly/config.ini.example")
        if not example.exists():
            self.skipTest("Ly is not installed")
        known = re.findall(r"(?m)^([a-z_0-9]+) = ", example.read_text())
        for name in self.RETRO:
            text = self.ly.full(name)
            written = re.findall(r"(?m)^([a-z_0-9]+) = ", text)
            self.assertEqual(sorted(written), sorted(known), name)             # the whole of Ly 1.4's key set, none twice

    def test_the_screen_is_simple_with_a_big_clock(self):
        cfg = self.ly.parse(self.ly.full("slab-workspace"))
        self.assertEqual((cfg["animation"], cfg["bigclock"], cfg["blank_box"]), ("none", "en", "true"))
        self.assertEqual((cfg["bg"], cfg["box_title"], cfg["lang"]), ("0x001B1B1E", "Login", "zoria-slab"))

    def test_your_settings_are_carried_and_the_old_look_is_not(self):
        current = ("battery_id = BAT7\nshutdown_cmd = /sbin/halt\nanimation = colormix\nbg = 0x00123456\nbox_title = OLD\nnumlock = true\n"
                   "[cmd:F8]\ncmd = touch /tmp/x\nname = mine\n")
        text = self.ly.full("slab-workspace", current)
        cfg = self.ly.parse(text)
        self.assertEqual((cfg["battery_id"], cfg["shutdown_cmd"], cfg["numlock"]), ("BAT7", "/sbin/halt", "true"))
        self.assertEqual((cfg["animation"], cfg["bg"], cfg["box_title"]), ("none", "0x001B1B1E", "Login"))   # the look is ours
        self.assertIn("[cmd:F8]\ncmd = touch /tmp/x", text)                                              # custom commands are kept

    def test_a_missing_value_takes_lys_default(self):
        cfg = self.ly.parse(self.ly.full("slab-workspace", ""))
        self.assertEqual((cfg["shutdown_key"], cfg["restart_key"], cfg["service_name"]), ("F1", "F2", "ly"))

    def test_every_key_is_a_real_ly_key(self):
        example = Path("/etc/ly/config.ini.example")
        if not example.exists():
            self.skipTest("Ly is not installed")
        import re
        known = set(re.findall(r"(?m)^([a-z_0-9]+) = ", example.read_text()))
        for name in self.RETRO:
            self.assertLessEqual(set(self.ly.keys(name)), known, name)
            self.assertLessEqual(set(self.ly.SIMPLE), known)

    def test_the_installer_stages_files_and_never_uses_sudo_itself(self):
        import subprocess
        script = ROOT / "scripts/install-ly.sh"
        text = script.read_text()
        self.assertNotIn("\nsudo ", text)                             # sudo appears only inside echo, for you to run
        self.assertEqual(subprocess.run(["sh", "-n", str(script)]).returncode, 0)
        if Path("/etc/ly/config.ini").exists():
            out = subprocess.run(["sh", str(script), "slab-workspace"], capture_output=True, text=True, timeout=60).stdout
            self.assertIn("sudo install", out)
            # Ly loads the filename named by lang= in the staged config.
            self.assertIn("/etc/ly/lang/zoria-slab.ini", out)


class BashPromptTests(unittest.TestCase):
    """The prompt is what a real interactive bash shows once the session's PROMPT_COMMAND has run (no bashrc involved)."""

    def ps1(self, preset, script, keep=False):
        import bash
        import shutil
        if not shutil.which("bash"):
            self.skipTest("bash is not installed")
        with tempfile.TemporaryDirectory() as tmp:
            file = bash.apply(preset, tmp)
            env = {"PATH": os.environ["PATH"], "HOME": tmp, "PROMPT_COMMAND": f'. "{file}"', "TERM": "xterm"}
            if keep:
                env["ZORIA_KEEP_PROMPT"] = "1"
            result = subprocess.run(["bash", "--norc", "--noprofile", "-i"], input=script, env=env, capture_output=True, text=True, cwd=tmp)
            return re.findall(r"<<(.*?)>>", result.stdout, re.S), tmp

    def test_the_retro_preset_has_its_own_prompt(self):
        self.assertEqual(self.ps1("nextstep", 'echo "<<$PS1>>"\n')[0], [r"\h:\w> "])

    def test_default_prompt_marks_a_failed_command_in_red(self):
        got, _ = self.ps1("standard", 'true\necho "<<$PS1>>"\nfalse\necho "<<$PS1>>"\n')
        self.assertIn("[32m", got[0])
        self.assertIn("[31m", got[1])

    def test_a_prompt_of_your_own_is_kept_on_request(self):
        got, _ = self.ps1("nextstep", 'echo "<<$PS1>>"\necho "<<$PROMPT_COMMAND>>"\n', keep=True)
        self.assertNotIn(r"\h:\w> ", got[0])
        self.assertEqual(got[1], "")

    def test_the_file_is_written_once_and_never_outside_the_profile(self):
        import bash
        with tempfile.TemporaryDirectory() as tmp:
            path = bash.apply("nextstep", tmp)
            self.assertEqual(path, Path(tmp) / "zoria/bash-prompt.bash")
            stamp = path.stat().st_mtime_ns
            bash.apply("nextstep", tmp)
            self.assertEqual(path.stat().st_mtime_ns, stamp)
            with self.assertRaises(KeyError):
                bash.apply("nope", tmp)


class KeysheetTests(unittest.TestCase):
    def test_sheet_matches_adapter_table(self):
        import json, os, subprocess
        with tempfile.TemporaryDirectory() as home:   # never read the real user's bindings
            env = {**os.environ, "ZORIA_BASE_CONFIG_HOME": home}
            out = json.loads(subprocess.run([str(ROOT / "bin/zoria-helper"), "adapter", "keysheet"], capture_output=True, text=True, check=True, env=env).stdout)
        self.assertEqual(len(out), len(keys.merged([])))
        self.assertIn({"key": "Meta+/", "label": "this key sheet"}, out)


class AeroTests(unittest.TestCase):
    def test_blur_is_requested_on_both_compositors(self):
        h, _ = hyprland.render(tokens("aero"), [], ROOT)
        self.assertRegex(h, r"blur \{\s+enabled = true\s+size = 12\s+passes = 4")
        w, log = wayfire.render(tokens("aero"), [], ROOT)
        self.assertIn('blur_by_default = app_id is "dock" | app_id is "zoria-glass" | ', w)
        self.assertTrue(any("namespace rule" in l for l in log))

    def test_non_glass_presets_do_not_blur(self):
        w, _ = wayfire.render(tokens("blackout"), [], ROOT)
        self.assertIn("blur_by_default = none", w)


class AeroNativeTests(unittest.TestCase):
    def test_hyprland_glass_titlebar_double_border_and_cursor(self):
        h, _ = hyprland.render(tokens("aero"), [], ROOT)
        self.assertIn("bar_blur = true", h)
        self.assertIn("borders-plus-plus", h)
        self.assertIn("hyprctl setcursor zoria-cirrus 24", h)
        self.assertIn("hyprbars-button = rgba(c9473eff), 24", h)   # wide red close

    def test_wayfire_stock_uses_title_tint_and_cursor(self):
        w, log = wayfire.render(tokens("aero"), [], ROOT)
        self.assertIn("active_color = 0.1843 0.5608 0.8471 0.5490", w)          # the deeper liquid-sky glass (D34)
        self.assertIn("cursor_theme = zoria-cirrus", w)
        self.assertTrue(any("title bar tint" in l for l in log))

    def test_other_presets_have_no_cursor_or_inner_border(self):
        h, _ = hyprland.render(tokens("blackout"), [], ROOT)
        self.assertNotIn("setcursor", h)
        self.assertNotIn("borders-plus-plus", h)


class ToolkitTests(unittest.TestCase):
    def setUp(self):
        import toolkit
        self.toolkit = toolkit

    def test_gtk_block_is_merged_not_overwritten(self):
        with tempfile.TemporaryDirectory() as home, tempfile.TemporaryDirectory() as data:
            css = Path(home) / "gtk-4.0/gtk.css"
            css.parent.mkdir()
            css.write_text("button { color: red; }\n")
            self.toolkit.apply("aero", home, data)
            first = css.read_text()
            self.assertTrue(first.startswith("button { color: red; }\n"))
            self.assertIn("@define-color accent_bg_color #BFE3FA;", first)
            self.toolkit.apply("midnight", home, data)
            second = css.read_text()
            self.assertEqual(second.count(self.toolkit.BEGIN), 1)
            self.assertIn("button { color: red; }", second)
            self.assertIn("@define-color accent_bg_color #7AA2F7;", second)

    def test_qt6ct_palette_has_22_roles_per_state(self):
        _, sc = __import__("tokens").scheme("blackout")
        for line in self.toolkit.qt6ct_palette(sc).splitlines()[1:]:
            self.assertEqual(len(line.split("=")[1].split(", ")), 22)

    def test_square_presets_drop_csd_rounding(self):
        _, sc = __import__("tokens").scheme("blackout")
        self.assertIn("window.csd", self.toolkit.gtk_css("BLACKOUT", sc))
        _, sc = __import__("tokens").scheme("aero")
        self.assertNotIn("window.csd", self.toolkit.gtk_css("AERO", sc))

    def test_never_touches_kdeglobals(self):
        with tempfile.TemporaryDirectory() as home, tempfile.TemporaryDirectory() as data:
            files = self.toolkit.apply("terminal", home, data)
            self.assertFalse(any(f.name == "kdeglobals" for f in files))
            self.assertTrue((Path(data) / "color-schemes/ZORIA TERMINAL.colors").exists())


class LockTests(unittest.TestCase):
    def setUp(self):
        import lock
        self.lock = lock

    def test_aero_lock_is_blurred_wallpaper_with_glass_tile(self):
        text = self.lock.render("aero", ROOT)
        self.assertIn("liquid-sky.png", text)
        self.assertRegex(text, r"blur_passes = 3")
        self.assertIn("shape {", text)
        self.assertIn("rounding = 12", text)

    def test_flat_presets_have_no_image_or_frame(self):
        text = self.lock.render("blackout", ROOT)
        self.assertNotIn("path =", text)
        self.assertNotIn("shape {", text)

    def test_apply_writes_the_generated_file(self):
        with tempfile.TemporaryDirectory() as home:
            path = self.lock.apply("terminal", home, ROOT)
            self.assertTrue(path.read_text().startswith("# Generated by ZORIA"))
            faced = path.with_name("hyprlock-face.conf").read_text()            # the one labwc-lock.sh takes while there is a picture
            self.assertIn(f"path = {home}/zoria/lock-face.png\n", faced)
            self.assertNotIn("lock-face", path.read_text())

    def test_every_lock_screen_says_whose_it_is(self):
        """25 presets did not (2026-12-22, the user: "tożsamość użytkownika na lockscreenie")."""
        from tokens import PRESETS
        gecos = pwd.getpwuid(os.getuid()).pw_gecos.split(",")[0].strip()
        name = gecos if gecos and not re.search(r"[$#<>&\\\n]", gecos) else "$USER"
        framed = 0
        for preset in PRESETS:
            plain, faced = self.lock.render(preset, ROOT), self.lock.render(preset, ROOT, "/x/face.png")
            if "shape {" in plain:                                              # these had the login in their frame already
                framed += 1
                self.assertIn("$USER\n", plain, preset)
                self.assertEqual(plain, faced, preset)
                continue
            for text in (plain, faced):
                self.assertEqual(text.count(f"text = {name}\n"), 1, preset)
            self.assertNotIn("image {", plain, preset)
            picture = re.search(r"image \{\n(.*?)\n\}", faced, re.S)[1]
            self.assertIn("path = /x/face.png", picture)
            # nothing lies on anything else: today's line, the picture, the name, the field, from top to bottom
            y = lambda block: int(re.search(r"position = 0, (-?\d+)", block)[1])
            field = re.search(r"input-field \{\n(.*?)\n\}", faced, re.S)[1]
            label = faced[faced.index(f"text = {name}\n"):]
            self.assertLess(y(picture) + 44, 70 - 12, preset)
            self.assertLess(y(label) + 14, y(picture) - 44, preset)
            self.assertLess(y(field) + 23, y(label) - 14, preset)
            round_field = int(re.search(r"rounding = (\d+)", field)[1]) > 0
            self.assertIn("rounding = -1" if round_field else "rounding = 0", picture, preset)
        self.assertGreater(framed, 5)

    def test_wallpapers_exist_with_the_right_size(self):
        from PIL import Image
        for name in ("sky-glass.png", "neon-city.png", "liquid-sky.png", "magnesium-slab.png", "wireframe-horizon.png"):
            self.assertEqual(Image.open(ROOT / "assets/wallpapers" / name).size, (1920, 1080))


class VariantTests(unittest.TestCase):
    def test_ten_variants_each_with_tint_and_glow(self):
        from tokens import variants
        v = variants()
        self.assertEqual(len(v), 10)
        self.assertEqual(v["sky"]["tint"], "#4F8FD6")
        for item in v.values():
            self.assertRegex(item["tint"], r"^#[0-9A-F]{6}$")
            self.assertRegex(item["glow"], r"^#[0-9A-F]{6}$")

    def test_variant_changes_only_the_glass_colours(self):
        from tokens import with_variant
        base = tokens("aero")
        t = with_variant(base, "Leaf")
        self.assertEqual(t["titlebar"]["bg"], "#4FA85A8C")
        self.assertNotEqual(t["border.active"], base["border.active"])
        for key in ("radius", "shadow", "blur", "anim", "win.placement", "cursor"):
            self.assertEqual(t[key], base[key])

    def test_unknown_variant_is_ignored(self):
        from tokens import with_variant
        self.assertEqual(with_variant(tokens("aero"), "nope"), tokens("aero"))

    def test_apply_uses_the_saved_variant_for_glass_presets_only(self):
        import apply as ap
        with tempfile.TemporaryDirectory() as home:
            os_env = {"ZORIA_BASE_CONFIG_HOME": home}
            import os
            old = {k: os.environ.get(k) for k in os_env}
            os.environ.update(os_env)
            try:
                (Path(home) / "zoria").mkdir()
                (Path(home) / "zoria/variant").write_text("Violet\n")
                text, _, _ = ap.apply("wayfire", "aero", dry_run=True)
                self.assertIn("0.5412 0.3608 0.7882 0.5490", text)      # #8A5CC9 at 0x8C alpha
                text, _, _ = ap.apply("wayfire", "midnight", dry_run=True)
                self.assertNotIn("0.5412 0.3608 0.7882", text)
            finally:
                for k, v in old.items():
                    if v is None:
                        os.environ.pop(k, None)
                    else:
                        os.environ[k] = v


class KeyTests(unittest.TestCase):
    def test_no_insight_key_any_more(self):
        # Super+I belongs to the window scanner now (tests/test_helper.py), not to the old insight overlay
        self.assertEqual(dict(keys.DEFAULT_KEYS)["Meta+I"], ("qs", "ui:scanner"))
        h, _ = hyprland.render(tokens("aero"), [], ROOT)
        self.assertNotIn("insight", h)
        w, _ = wayfire.render(tokens("aero"), [], ROOT)
        self.assertNotIn("insight", w)
        self.assertEqual(w.count("[command]"), 1)

    def test_other_presets_keep_dwindle_and_hyprbars(self):
        h, _ = hyprland.render(tokens("aero"), [], ROOT)
        self.assertIn("layout = dwindle", h)
        self.assertIn("hyprbars", h)
        w, _ = wayfire.render(tokens("aero"), [], ROOT)
        self.assertNotIn("[window-rules]", w)


class SessionSafetyTests(unittest.TestCase):
    def test_files_written_elsewhere_never_start_a_session(self):
        import apply as ap
        with tempfile.TemporaryDirectory() as tmp:
            for comp in ("hyprland", "wayfire"):
                path = Path(tmp) / f"{comp}.conf"
                ap.apply(comp, "standard", out=str(path))
                self.assertNotIn("session.sh", path.read_text())
        text, _, _ = ap.apply("wayfire", "standard", dry_run=True)
        self.assertNotIn("session.sh", text)

    def test_real_render_still_autostarts(self):
        w, _ = wayfire.render(tokens("standard"), [], ROOT)
        self.assertIn("session.sh wayfire", w)

    def test_session_script_refuses_to_run_outside_the_login_entry(self):
        import subprocess
        r = subprocess.run(["sh", str(ROOT / "scripts/session.sh"), "wayfire"], capture_output=True, text=True,
                           env={"PATH": os.environ["PATH"]})
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("refusing", r.stderr)

    def test_toolkit_writes_a_scheme(self):
        import toolkit
        with tempfile.TemporaryDirectory() as h, tempfile.TemporaryDirectory() as d:
            toolkit.apply("midnight", h, d)
            self.assertIn("@define-color accent_bg_color #7AA2F7;", (Path(h) / "gtk-4.0/gtk.css").read_text())


class StockSessionTests(unittest.TestCase):
    """The stock Hyprland / Wayfire sessions: the user's own config gets one marked ZORIA part, never more."""
    LUA = 'local mainMod = "SUPER"\nhl.bind(mainMod .. " + Q", hl.dsp.exec_cmd("alacritty"))\n' \
          'hl.bind("XF86AudioMute", hl.dsp.exec_cmd("x"))\nfor i = 1, 10 do\n    local key = i % 10\n' \
          '    hl.bind(mainMod .. " + " .. key, hl.dsp.focus({ workspace = i }))\nend\n'

    def test_mouse_acceleration_is_off_unless_asked(self):
        t = tokens("graphite-flow")
        self.assertIn("accel_profile = flat", hyprland.render(t, [], ROOT)[0])
        self.assertIn('accel_profile = "flat"', hyprland.render_lua(t, [], ROOT)[0])
        self.assertIn("mouse_accel_profile = flat", wayfire.render(t, [], ROOT)[0])
        self.assertIn("mouse_accel_profile = adaptive", wayfire.render({**t, "input.accel": "adaptive"}, [], ROOT)[0])

    def test_alt_tab_and_media_keys_on_both(self):
        h, _ = hyprland.render(tokens("graphite-flow"), [], ROOT)
        w, _ = wayfire.render(tokens("graphite-flow"), [], ROOT)
        self.assertIn("bind = ALT, Tab, cyclenext", h)
        self.assertIn("bind = ALT SHIFT, Tab, cyclenext, prev", h)
        self.assertIn("bindel = , XF86AudioRaiseVolume, exec, wpctl", h)
        self.assertIn("switcher", w.split("plugins = ")[1].split("\n")[0].split())
        self.assertIn("next_view = none", w)                              # the shell's list takes Alt+Tab by default
        self.assertIn("binding_switch_next = <alt> KEY_TAB", w)
        self.assertIn("action run switch:prev", w)
        native, _ = wayfire.render({**tokens("graphite-flow"), "switcher": "native"}, [], ROOT)
        self.assertIn("next_view = <alt> KEY_TAB", native)
        self.assertNotIn("switch:next", native)
        self.assertIn("close_top_view = <super> KEY_Q | <alt> KEY_F4", w)
        self.assertIn("repeatable_binding_", w)

    def test_autostart_marks_a_login_session(self):
        h, _ = hyprland.render(tokens("graphite-flow"), [], ROOT)
        w, _ = wayfire.render(tokens("graphite-flow"), [], ROOT)
        lua, _ = hyprland.render_lua(tokens("graphite-flow"), [], ROOT)
        for text in (h, w, lua):
            self.assertIn("ZORIA_REAL_SESSION=1 sh", text)
        lua, _ = hyprland.render_lua(tokens("graphite-flow"), [], ROOT, autostart=False)
        self.assertNotIn("session.sh", lua)

    def test_users_own_lua_binds_win(self):
        taken = hyprland.user_bound(self.LUA)
        self.assertIn((frozenset({"SUPER"}), "q"), taken)
        self.assertIn((frozenset({"SUPER"}), "3"), taken)
        self.assertIn((frozenset(), "xf86audiomute"), taken)
        lua, log = hyprland.render_lua(tokens("graphite-flow"), [], ROOT, taken=taken)
        self.assertNotIn('"SUPER + Q"', lua)
        self.assertNotIn('"XF86AudioMute"', lua)
        self.assertIn('"SUPER + space"', lua)
        self.assertIn("cycle_next({ next = false })", lua)
        self.assertTrue(any("Meta+Q" in l for l in log))

    def test_lua_block_is_written_once_and_keeps_the_rest(self):
        with tempfile.TemporaryDirectory() as tmp:
            user = Path(tmp) / "hyprland.lua"
            user.write_text(self.LUA)
            for _ in range(2):
                hyprland.install_lua("-- generated\n", user)
            text = user.read_text()
            self.assertEqual(text.count(hyprland.LUA_BEGIN), 1)
            self.assertTrue(text.startswith(self.LUA))
            self.assertEqual((Path(tmp) / "zoria.lua").read_text(), "-- generated\n")

    def test_the_blocks_of_the_shells_earlier_names_go_and_a_copy_stays(self):
        """Wayfire reads the whole file: a block left from ReviSH or ZAIAC went on binding the middle button (2026-12-22)."""
        old = "[command]\nbinding_button_0 = BTN_MIDDLE\ncommand_button_0 = qs old\n"
        before = (f"[core]\nxwayland = true\n# >>> revish (generated; edit through ReviSH settings)\n{old}# <<< revish\n"
                  f"# >>> zaiac (generated; edit through ZAIAC settings)\n{old}# <<< zaiac\n"
                  "# >>> skein (yours, not ZORIA's)\n[command]\nbinding_skein = <super> KEY_S\n# <<< skein\n")
        text, _ = wayfire.render(dict(tokens("GHOST"), ring="off"), [], ROOT)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "wayfire.ini"
            path.write_text(before)
            wayfire.install(text, path)
            now = path.read_text()
            for gone in ("revish", "zaiac", "BTN_MIDDLE"):
                self.assertNotIn(gone, now.replace(str(ROOT), ""))
            for kept in ("xwayland = true", "binding_skein = <super> KEY_S", "# <<< skein", "# >>> zoria"):
                self.assertIn(kept, now)
            self.assertEqual((Path(tmp) / "wayfire.ini.before-cleanup").read_text(), before)
            wayfire.install(text, path)
            self.assertEqual(path.read_text(), now)
            path.write_text("# >>> zaiac (generated)\n[command]\nbinding_a = <super> KEY_A\n")      # no end: whose the rest is cannot be told
            wayfire.install(text, path)
            self.assertIn("binding_a", path.read_text())

    def test_wayfire_keeps_the_users_plugins(self):
        with tempfile.TemporaryDirectory() as tmp:
            user = Path(tmp) / "wayfire.ini"
            user.write_text("[core]\nplugins = \\\n  cube \\\n  expo\n[cube]\nactivate = <ctrl> BTN_LEFT\n")
            text, _ = wayfire.render(tokens("graphite-flow"), [], ROOT)
            wayfire.install(text, user, keep_user_plugins=True)
            wayfire.install(text, user, keep_user_plugins=True)
            out = user.read_text()
            self.assertEqual(out.count(wayfire.BEGIN), 1)
            block = out.split(wayfire.BEGIN)[1]
            plugins = block.split("plugins = ")[1].split("\n")[0].split()
            self.assertEqual(plugins[:2], ["cube", "expo"])
            self.assertIn("switcher", plugins)
            self.assertIn("activate = <ctrl> BTN_LEFT", out)

    def test_a_users_binding_on_an_zoria_key_is_switched_off_not_edited(self):
        with tempfile.TemporaryDirectory() as tmp:
            user = Path(tmp) / "wayfire.ini"
            own = "[command]\nbinding_terminal = <super> KEY_ENTER\ncommand_terminal = konsole\nbinding_mine = <super> KEY_Z\ncommand_mine = foo\n"
            user.write_text(own)
            text, _ = wayfire.render(tokens("graphite-flow"), [], ROOT)
            wayfire.install(text, user, keep_user_plugins=True)
            out = user.read_text()
            self.assertTrue(out.startswith(own))
            block = out.split(wayfire.BEGIN)[1]
            self.assertIn("binding_terminal = none", block)
            self.assertNotIn("binding_mine = none", block)
            self.assertIn("with-profile.sh alacritty", block)

    def test_stock_part_follows_the_opt_out_and_never_a_test_file(self):
        import apply as ap
        with tempfile.TemporaryDirectory() as tmp:
            os.environ["ZORIA_BASE_CONFIG_HOME"] = tmp
            try:
                (Path(tmp) / "hypr").mkdir()
                lua = Path(tmp) / "hypr/hyprland.lua"
                lua.write_text(self.LUA)
                ap.apply("hyprland", "graphite-flow", out=str(Path(tmp) / "elsewhere.conf"))
                self.assertEqual(lua.read_text(), self.LUA)
                (Path(tmp) / "zoria").mkdir()
                (Path(tmp) / "zoria/stock-off").write_text("")
                ap.apply("hyprland", "graphite-flow")
                self.assertEqual(lua.read_text(), self.LUA)
                (Path(tmp) / "zoria/stock-off").unlink()
                ap.apply("hyprland", "graphite-flow")
                self.assertIn(hyprland.LUA_BEGIN, lua.read_text())
            finally:
                os.environ.pop("ZORIA_BASE_CONFIG_HOME", None)

    def test_session_script_refuses_inside_a_test(self):
        import subprocess
        r = subprocess.run(["sh", str(ROOT / "scripts/session.sh"), "wayfire"], capture_output=True, text=True,
                           env={"PATH": os.environ["PATH"], "ZORIA_REAL_SESSION": "1", "ZORIA_TEST": "1"})
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("inside a test", r.stderr)

    def test_hyprland_and_wayfire_share_a_private_profile(self):
        import importlib
        sys.path.insert(0, str(ROOT / "tests/shim"))
        sp = importlib.import_module("session_paths")
        with tempfile.TemporaryDirectory() as tmp:
            os.environ["ZORIA_BASE_CONFIG_HOME"] = tmp
            try:
                self.assertEqual(sp.session_profile("hyprland"), sp.session_profile("wayfire"))
                self.assertEqual(sp.session_profile("hyprland"), Path(tmp) / "zoria/profiles/native")
                self.assertIsNone(sp.session_profile("kwin"))
                self.assertEqual(sp.labwc_profile(), Path(tmp) / "zoria/profiles/labwc")
            finally:
                os.environ.pop("ZORIA_BASE_CONFIG_HOME", None)

    def test_no_plasma_colour_scheme_outside_kde(self):
        import subprocess
        with tempfile.TemporaryDirectory() as tmp:
            env = {"PATH": os.environ["PATH"], "HOME": tmp, "XDG_CONFIG_HOME": tmp + "/cfg", "ZORIA_BASE_CONFIG_HOME": tmp + "/cfg",
                   "XDG_DATA_HOME": tmp + "/data", "ZORIA_COMPOSITOR": "wayfire"}
            subprocess.run(["sh", str(ROOT / "scripts/theme-apply.sh"), "--bg", "#000000", "--fg", "#ffffff", "--accent", "#ff0000"],
                           capture_output=True, text=True, env=env)
            # Plasma is never repainted from another desktop: no per-palette scheme, nothing in the global kdeglobals. The
            # one file outside the profile is the scheme KDE's applications pick by name (2026-12-09: Gwenview kept light
            # toolbars under a dark preset without it; tests/kde_apps_theme.py).
            schemes = sorted(p.name for p in (Path(tmp) / "data/color-schemes").iterdir())
            self.assertEqual(schemes, ["ZORIA-Live.colors"])
            self.assertIn("BackgroundNormal=0,0,0", (Path(tmp) / "data/color-schemes/ZORIA-Live.colors").read_text())
            self.assertFalse((Path(tmp) / "cfg/kdeglobals").exists())
            profile = Path(tmp) / "cfg/zoria/profiles/native/kdeglobals"
            if profile.exists():
                self.assertIn("[UiSettings]\nColorScheme=ZORIA-Live", profile.read_text())


class SystemLookTests(unittest.TestCase):
    def test_schemes_without_a_face_set_no_font(self):
        import toolkit
        _, sc = __import__("tokens").scheme("blackout")
        self.assertNotIn("font-family", toolkit.gtk_css("BLACKOUT", sc))

    def test_no_preset_writes_a_fish_prompt_unless_it_has_one(self):
        import prompt
        with tempfile.TemporaryDirectory() as home:
            path = prompt.apply("nextstep", home)
            self.assertIn("fish_prompt", path.read_text())
            self.assertIsNone(prompt.apply("aero", home))
            self.assertFalse(path.exists())

    def test_wayfire_title_text_can_be_read_on_both_frames(self):
        # The stock decoration has one text colour for focused and unfocused windows (its default is white).
        for preset in PRESETS:
            t = tokens(preset)
            if not t["titlebar"]["height"]:
                continue
            on, off, text = wayfire.title_colours(t)
            self.assertGreaterEqual(wayfire._contrast(text, on), 4.5, preset)
            self.assertGreaterEqual(wayfire._contrast(text, off), 3, preset)
        t = tokens("maximalist")                          # a light frame: dark text, not the default white
        self.assertEqual(wayfire.title_colours(t)[2], t["titlebar"]["bg"])
        self.assertIn("font_color = " + wayfire.color(t["titlebar"]["bg"]), wayfire.render(t, root=ROOT)[0])
        t = tokens("standard")                            # frames that already work keep their colours
        self.assertEqual(wayfire.title_colours(t), (t["titlebar"]["bg"], t["border.inactive"], t["titlebar"]["fg"]))

    def test_a_see_through_title_bar_is_never_filled_by_an_accent_frame(self):
        # LICHEN and RAKU: the frame is the accent, and shone through as a teal and an orange bar that hid the close button
        for preset in ("lichen", "raku", "porcelain"):
            t = tokens(preset)
            conf = dict(line.split(" = ", 1) for line in wayfire.deco_conf(t).splitlines() if " = " in line)
            shown = conf["title_bg_active"] if not conf["title_bg_active"].endswith("00") or len(conf["title_bg_active"]) == 7 else conf["band_active"]
            self.assertGreaterEqual(wayfire._contrast(conf["title_fg_active"], shown), 7, preset)
            self.assertGreaterEqual(wayfire._contrast(t["buttons.colors"]["close_bg"], shown), 3, preset)

    def test_zsh_directory_has_a_config_and_the_presets_prompt(self):
        import zsh
        with tempfile.TemporaryDirectory() as home:
            d = zsh.apply("nextstep", home)
            self.assertEqual(d, Path(home) / "zsh")
            self.assertIn("PROMPT='%m:%~> '", (d / "zoria-prompt.zsh").read_text())
            rc = (d / ".zshrc").read_text()
            self.assertIn('HISTFILE="$HOME/.zsh_history"', rc)          # history stays where zsh keeps it on every desktop
            self.assertIn("zoria/zshrc", rc)                             # your own additions
            self.assertNotIn('source "$HOME/.zshrc"', rc)                # ~/.zshrc belongs to the other desktops
            self.assertIn('source "$HOME/.zshenv"', (d / ".zshenv").read_text())
            self.assertIn('source "$HOME/.zprofile"', (d / ".zprofile").read_text())
            zsh.apply("standard", home)                                  # another preset replaces the prompt
            self.assertIn("vcs_info", (d / "zoria-prompt.zsh").read_text())
        self.assertIn("PROMPT='%m:%~> '", zsh.prompt("nextstep"))
        self.assertIn("vcs_info", zsh.prompt("terminal"))                # every other preset has the default prompt

    def test_zsh_files_load_in_zsh(self):
        import shutil
        import subprocess
        import zsh
        if not shutil.which("zsh"):
            self.skipTest("zsh is not installed")
        expect = {"standard": "~/Work/a", "nextstep": ":~/Work/a> "}
        show = 'for f in $precmd_functions; do $f; done; print -r -- "${(%%)PROMPT}"; alias mine 2>/dev/null'
        for preset, shown in expect.items():
            with tempfile.TemporaryDirectory() as tmp:
                home = Path(tmp) / "home"
                (home / "Work/a").mkdir(parents=True)
                (home / ".config/zoria").mkdir(parents=True)
                (home / ".config/zoria/zshrc").write_text("alias mine='echo yours'\n")
                d = zsh.apply(preset, Path(tmp) / "profile")
                env = {"HOME": str(home), "PATH": os.environ["PATH"], "TERM": "dumb", "ZDOTDIR": str(d), "XDG_CACHE_HOME": tmp + "/cache"}
                r = subprocess.run(["zsh", "-i", "-c", show], cwd=home / "Work/a", env=env, capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, preset)
                self.assertEqual(r.stderr, "", preset)
                self.assertIn(shown, r.stdout, preset)
                self.assertIn("mine='echo yours'", r.stdout, preset)        # ~/.config/zoria/zshrc is read
                (home / ".config/zoria/zshrc").write_text("PROMPT='own> '\nZORIA_KEEP_PROMPT=1\n")
                r = subprocess.run(["zsh", "-i", "-c", show], cwd=home, env=env, capture_output=True, text=True)
                self.assertIn("own> ", r.stdout, preset)                    # and may keep its own prompt

class RetroTests(unittest.TestCase):
    def test_retro_presets_float_cascade_and_do_not_animate_windows(self):
        for name in ("nextstep", "oxide", "brass"):
            t = tokens(name)
            self.assertEqual((t["win.default"], t["win.placement"], t["radius"]), ("floating", "cascade", 0))
            h, _ = hyprland.render(t, [], ROOT)
            self.assertIn("layout = dwindle", h)

    def test_button_blocks_follow_the_originals(self):
        w, _ = wayfire.render(tokens("nextstep"), [], ROOT)
        self.assertIn("button_order = minimize close", w)           # miniaturise and close
        w, _ = wayfire.render(tokens("porcelain"), [], ROOT)
        self.assertIn("button_order = close minimize maximize", w)  # close first
        w, _ = wayfire.render(tokens("terminal"), [], ROOT)
        self.assertRegex(w, r"(?m)^button_order = close$")          # a single button

    def test_gtk_bevels_have_a_consistent_light_direction(self):
        import toolkit
        _, sc = __import__("tokens").scheme("nextstep")
        css = toolkit.gtk_css("NEXTSTEP", sc)
        self.assertIn("inset 1px 1px #8B8B93, inset -1px -1px #0F0F11", css)      # raised: the machined light top-left (D34)
        self.assertIn("button:active, button:checked { box-shadow: inset 1px 1px #0F0F11, inset -1px -1px #8B8B93; }", css)   # sunken: flipped on purpose

    def test_retro_lock_is_a_slab_with_name_and_password(self):
        import lock
        for name, field in (("nextstep", "0F0F11"), ("oxide", "070708"), ("brass", "14130F"), ("rio", "777777")):
            text = lock.render(name, ROOT)
            self.assertIn(f"color = rgba({field}ff)", text)
            self.assertIn("Name:   $USER", text)
            self.assertIn("placeholder_text = Password:", text)

    def test_nextstep_prompt(self):
        import prompt
        with tempfile.TemporaryDirectory() as h:
            self.assertIn("prompt_hostname", prompt.apply("nextstep", h).read_text())

    def test_schemes_for_all_three_exist(self):
        import toolkit
        for name in ("nextstep", "oxide", "brass"):
            with tempfile.TemporaryDirectory() as h, tempfile.TemporaryDirectory() as d:
                toolkit.apply(name, h, d)


if __name__ == "__main__":
    unittest.main()
