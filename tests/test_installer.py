import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests/shim"))
import presets  # noqa: E402

LUA = 'local mainMod = "SUPER"\nhl.bind(mainMod .. " + Q", hl.dsp.window.close())\n'
INI = "[core]\nplugins = cube expo\n[command]\nbinding_terminal = <ctrl> <alt> KEY_T\ncommand_terminal = konsole\n"


def run(home, *args, env=None):
    """install.sh with a home of its own: nothing of the real user is read or written."""
    e = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "ZORIA_", "REVISH_", "ZAIAC_"))}
    e.update(HOME=str(home), **(env or {}))
    return subprocess.run(["sh", str(ROOT / "install.sh"), *args], env=e, stdin=subprocess.DEVNULL, capture_output=True, text=True)


class PresetData(unittest.TestCase):
    def test_public_names_and_keys_meet(self):
        self.assertEqual(presets.public("bsd"), "BLACK/RED")
        self.assertEqual(presets.public("black/red"), "BLACK/RED")
        self.assertEqual(presets.public("graphite-flow"), "GRAPHITE FLOW")
        self.assertEqual(presets.public("Rio"), "RIO")
        with self.assertRaises(KeyError):
            presets.public("nope")

    def test_every_preset_has_a_bundle(self):
        for name in presets.names():
            self.assertIn("theme.fg", presets.bundle(name), name)


@unittest.skipUnless(any((Path(d) / n).exists() for d in os.environ.get("PATH", "").split(":") for n in ("Hyprland", "wayfire")) and
                     any((Path(d) / "qs").exists() for d in os.environ.get("PATH", "").split(":")), "needs qs and a compositor")
class Installer(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.home = Path(self.tmp.name)
        (self.home / ".config/hypr").mkdir(parents=True)
        (self.home / ".config/hypr/hyprland.lua").write_text(LUA)
        (self.home / ".config/wayfire.ini").write_text(INI)

    def tearDown(self):
        self.tmp.cleanup()

    def settings(self):
        files = list((self.home / ".local/state/zoria/native/quickshell/by-shell").glob("*/settings.json"))
        return json.loads(files[0].read_text()) if files else None

    def test_check_writes_nothing(self):
        r = run(self.home, "--check")
        self.assertIn("== required", r.stdout)
        self.assertFalse((self.home / ".config/zoria").exists())
        self.assertEqual((self.home / ".config/hypr/hyprland.lua").read_text(), LUA)

    def test_install_sets_up_the_user_and_never_calls_sudo(self):
        r = run(self.home, "--preset", "BLACK/RED", env={"PATH": f"{self.home}/bin:{os.environ['PATH']}"})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual((self.home / ".config/zoria/preset").read_text().strip(), "bsd")
        self.assertEqual(self.settings()["config.presetName"], "BLACK/RED")
        self.assertTrue((self.home / ".config/zoria/profiles/native").is_dir())
        self.assertTrue(any((self.home / ".local/share/icons").iterdir()))
        # Bundled mono icon themes install automatically with upstream authors/licences preserved
        self.assertTrue((self.home / ".local/share/icons/Suru++-Asprómauros/ZORIA-PROVENANCE.json").is_file())
        self.assertTrue((self.home / ".local/share/icons/Cawnonical Mono-Glyph Icon Suite (Black)/ZORIA-PROVENANCE.json").is_file())
        self.assertIn("sudo install -Dm644", r.stdout)                       # printed, not run
        self.assertIn("(run these yourself", r.stdout)
        backups = list((self.home / ".config/zoria/migration-backups").glob("install-*"))
        self.assertEqual(len(backups), 1)
        self.assertEqual((backups[0] / "wayfire.ini").read_text(), INI)

    def test_a_part_left_out_is_not_installed(self):
        r = run(self.home, "--preset", "BLACK/RED", "--without", "icons,fish,rc", env={"PATH": f"{self.home}/bin:{os.environ['PATH']}"})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertFalse((self.home / ".local/share/icons/Suru++-Asprómauros").exists())
        self.assertFalse((self.home / ".config/fish/conf.d/zoria.fish").exists())
        self.assertFalse((self.home / ".config/zoria/rc/zoria.rc").exists())
        self.assertFalse((self.home / ".local/bin/zoria").exists())             # neither shell: no command for them
        self.assertEqual(r.stdout.count("left out"), 3)
        only_rc = run(self.home, "--preset", "BLACK/RED", "--without", "fish", "--with", "rc", env={"PATH": f"{self.home}/bin:{os.environ['PATH']}"})
        self.assertEqual(only_rc.returncode, 0, only_rc.stdout + only_rc.stderr)
        self.assertTrue((self.home / ".config/zoria/rc/zoria.rc").is_file())  # asked for, rc or not
        self.assertTrue((self.home / ".local/bin/zoria").is_symlink())
        self.assertFalse((self.home / ".config/fish/conf.d/zoria.fish").exists())

    def test_the_parts_alone_later_take_away_and_bring_back(self):
        """./install.sh --parts (ROADMAP 10): only the parts change; minimal takes ZORIA's programs away, full brings them back."""
        def parts(answer):
            a = self.home / "answers"
            a.write_text(answer + "\ny\n")
            r = run(self.home, "--parts", env={"ZORIA_INSTALL_ANSWERS": str(a), "ZORIA_INSTALL_INSTALLED": "fuse3 fish mpv qt6-webengine bubblewrap libvterm", "NO_COLOR": "1"})
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertNotIn("not found", r.stdout + r.stderr)
            self.assertNotIn("1. Compositors", r.stdout)
            return r.stdout
        out = parts("f")
        self.assertRegex(out, r"as they are: \w+, \w+")               # and names them
        self.assertTrue((self.home / ".config/fish/conf.d/zoria.fish").is_file())
        self.assertTrue((self.home / ".local/share/applications/dragnet.desktop").is_file())
        self.assertFalse((self.home / ".config/zoria/parts-out").exists())     # full keeps nothing to remember
        out = parts("m")
        self.assertIn("left out: fs, fish", out)
        kept = (self.home / ".config/zoria/parts-out").read_text().split()
        # rc counts only where an rc is installed (else it is out by itself), as the helper sees this computer
        listed = subprocess.run([str(ROOT / "bin/zoria-helper"), "install", "--parts"], capture_output=True, text=True,
                                env={**os.environ, "HOME": str(self.home)}).stdout.splitlines()
        rc_here = any(ln.split("\t")[0] == "rc" and ln.split("\t")[4] == "1" for ln in listed)
        want = ["fs", "fish", "menu", "weles", "index", "lacquer", "locket", "trawl", "nox", "siphon", "strata", "scrim", "sysadmin", "wpenguins", "raven", "cart"] + (["rc"] if rc_here else [])
        self.assertEqual(sorted(kept), sorted(want))
        self.assertFalse((self.home / ".config/fish/conf.d/zoria.fish").exists())
        self.assertFalse((self.home / ".local/share/applications/dragnet.desktop").exists())
        self.assertFalse((self.home / ".local/bin/weles").is_symlink())
        self.assertFalse((self.home / ".local/bin/zoria").is_symlink())
        self.assertEqual((self.home / ".config/hypr/hyprland.lua").read_text(), LUA)   # nothing else of the setup is touched
        self.assertFalse((self.home / ".config/zoria/preset").exists())
        out = parts("f")
        self.assertIn("added: fs, fish", out)
        self.assertTrue((self.home / ".config/fish/conf.d/zoria.fish").is_file())
        self.assertFalse((self.home / ".config/zoria/parts-out").exists())

    def test_stock_parts_are_marked_and_your_lines_stay(self):
        run(self.home)
        lua = (self.home / ".config/hypr/hyprland.lua").read_text()
        ini = (self.home / ".config/wayfire.ini").read_text()
        if (self.home / ".config/hypr/zoria.lua").exists():
            self.assertTrue(lua.startswith(LUA))
            self.assertEqual(lua.count("-- >>> zoria"), 1)
            self.assertNotIn('"SUPER + q"', (self.home / ".config/hypr/zoria.lua").read_text())     # your Super+Q stays yours
        if "# >>> zoria" in ini:
            self.assertTrue(ini.startswith(INI))
            self.assertIn("binding_terminal = none", ini)                       # ZORIA binds Ctrl+Alt+T itself
            self.assertIn("ZORIA_REAL_SESSION=1 sh", ini)

    def test_a_second_run_keeps_your_settings_unless_a_preset_is_named(self):
        run(self.home, "--preset", "MIDNIGHT")
        run(self.home)
        self.assertEqual(self.settings()["config.presetName"], "MIDNIGHT")
        run(self.home, "--preset", "rio")
        self.assertEqual(self.settings()["config.presetName"], "RIO")
        state = next((self.home / ".local/state/zoria/native/quickshell/by-shell").glob("*"))
        self.assertTrue(list(state.glob("settings.json.before-install-*")))

    def test_the_interface_is_written_and_kept(self):
        # ROADMAP Open work 7.7: CART first opens CART at the start and lets the guide button open it from the desktop
        path = {"PATH": f"{self.home}/bin:{os.environ['PATH']}"}
        run(self.home, env=path)
        self.assertNotIn("config.cartAtStart", self.settings())                  # not asked: the desktop, nothing written
        r = run(self.home, "--interface", "cart", env=path)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("CART first", r.stdout)
        self.assertIs(self.settings()["config.cartAtStart"], True)
        self.assertIs(self.settings()["config.cartPadGuide"], True)
        run(self.home, "--preset", "rio", env=path)                                 # a new look keeps how the session starts
        self.assertEqual(self.settings()["config.presetName"], "RIO")
        self.assertIs(self.settings()["config.cartAtStart"], True)
        run(self.home, "--interface", "desktop", env=path)
        self.assertIs(self.settings()["config.cartAtStart"], False)
        self.assertIs(self.settings()["config.cartPadGuide"], True)               # the guide button stays as it was
        self.assertEqual(self.settings()["config.presetName"], "RIO")              # and nothing else changed
        self.assertEqual(run(self.home, "--interface", "tv").returncode, 2)

    def fake_sudo(self):
        """A sudo of this test's in ~/bin: it writes down what it was asked to run and runs nothing (no real /etc)."""
        (self.home / "bin").mkdir(exist_ok=True)
        log = self.home / "sudo.log"
        (self.home / "bin/sudo").write_text(f'#!/bin/sh\nprintf "%s\\n" "$*" >> "{log}"\n')
        (self.home / "bin/sudo").chmod(0o755)
        return log

    def test_cart_first_installs_the_pad_wake_rule_through_sudo(self):
        # ROADMAP 187: the rule is one of the setup's root steps, run with sudo only with --system (install.sh's yes)
        log = self.fake_sudo()
        path = {"PATH": f"{self.home}/bin:{os.environ['PATH']}"}
        rule = f"{ROOT}/integrations/udev/70-zoria-pad-wake.rules"
        r = run(self.home, "--interface", "desktop", env=path)
        self.assertNotIn("70-zoria-pad-wake.rules", r.stdout)                     # the desktop: not asked for
        r = run(self.home, "--interface", "cart", env=path)                         # no --system: printed, not run
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn(f"sudo install -Dm644 {rule} /etc/udev/rules.d/70-zoria-pad-wake.rules", r.stdout)
        self.assertIn("pad wake", r.stdout)
        self.assertFalse(log.exists())
        r = run(self.home, "--interface", "cart", "--system", env=path)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        ran = log.read_text().splitlines()
        self.assertIn(f"install -Dm644 {rule} /etc/udev/rules.d/70-zoria-pad-wake.rules", ran)
        self.assertIn("udevadm control --reload", ran)
        self.assertIn("udevadm trigger --action=change --subsystem-match=input --property-match=ID_INPUT_JOYSTICK=1", ran)
        log.unlink()
        r = run(self.home, "--pad-wake", "--system", env=path)                     # on the desktop, asked for
        self.assertIn(f"install -Dm644 {rule} /etc/udev/rules.d/70-zoria-pad-wake.rules", log.read_text().splitlines())

    def test_no_stock_leaves_your_files_alone(self):
        run(self.home, "--no-stock")
        self.assertEqual((self.home / ".config/hypr/hyprland.lua").read_text(), LUA)
        self.assertEqual((self.home / ".config/wayfire.ini").read_text(), INI)
        self.assertTrue((self.home / ".config/zoria/stock-off").exists())

    def test_uninstall_gives_your_files_back(self):
        run(self.home)
        r = run(self.home, "--uninstall")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual((self.home / ".config/hypr/hyprland.lua").read_text().strip(), LUA.strip())
        self.assertEqual((self.home / ".config/wayfire.ini").read_text().strip(), INI.strip())
        self.assertFalse((self.home / ".config/hypr/zoria.lua").exists())
        self.assertFalse((self.home / ".config/zoria/wayfire.ini").exists())

    def test_an_unknown_preset_is_refused_before_anything_is_written(self):
        r = run(self.home, "--preset", "nope")
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse((self.home / ".config/zoria").exists())


class NativeInput(unittest.TestCase):
    def call(self, home, *args, comp="wayfire"):
        e = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "ZORIA_", "REVISH_", "ZAIAC_"))}
        e.update(HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"), ZORIA_BASE_CONFIG_HOME=str(home / ".config"), ZORIA_COMPOSITOR=comp,
                 XDG_DATA_HOME=str(home / "data"))
        return subprocess.run(["sh", str(ROOT / "scripts/kde-input.sh"), *args], env=e, capture_output=True, text=True)

    def test_input_settings_are_the_sessions_own_outside_kde(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            (home / ".config/zoria").mkdir(parents=True)
            (home / ".config/zoria/preset").write_text("graphite-flow\n")
            before = json.loads(self.call(home, "get").stdout)
            self.assertEqual(before["repeatRate"], "25")
            for key, value in (("layouts", "pl,us"), ("repeatRate", "40"), ("numlock", "on"), ("metaKey", "shell"), ("desktops", "6")):
                self.assertEqual(self.call(home, "set", key, value).returncode, 0, key)
            after = json.loads(self.call(home, "get").stdout)
            self.assertEqual((after["layouts"], after["repeatRate"], after["numlock"], after["desktops"]), ("pl,us", "40", "on", "6"))
            ini = (home / ".config/zoria/wayfire.ini").read_text()
            for line in ("xkb_layout = pl,us", "kb_repeat_rate = 40", "kb_numlock_default_state = true", "binding_meta = <super>"):
                self.assertIn(line, ini)
            self.assertNotIn("kb_repeat_delay", ini)                               # never set: left to your own configuration
            self.assertFalse((home / ".config/kcminputrc").exists())               # nothing of KDE's is written
            self.assertFalse((home / ".config/kxkbrc").exists())
            self.call(home, "set", "repeatRate", "33", comp="hyprland")
            self.assertIn("repeat_rate = 33", (home / ".config/hypr/zoria.conf").read_text())

    def test_a_value_that_is_not_plain_is_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            r = self.call(home, "set", "layouts", "us\nexec = rm")
            self.assertNotEqual(r.returncode, 0)
            self.assertFalse((home / ".config/zoria/input.json").exists())


class AppThemes(unittest.TestCase):
    """Zed and the SDDM login screen follow the preset (zoria-helper's apps and login parts)."""
    def setUp(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import apps, sddm, toolkit
        self.apps, self.sddm, self.toolkit = apps, sddm, toolkit

    def test_zed_theme_is_private_and_your_settings_stay(self):
        with tempfile.TemporaryDirectory() as tmp:
            real, look = Path(tmp) / "cfg", Path(tmp) / "cfg/zoria/profiles/native"
            (real / "zed/themes").mkdir(parents=True)
            original = '// mine\n{\n  "vim_mode": true,\n  "theme": {\n    "mode": "system",\n    "light": "One Light",\n    "dark": "Mine",\n  },\n}\n'
            (real / "zed/settings.json").write_text(original)
            (real / "zed/themes/mine.json").write_text("{}")
            (real / "zed/keymap.json").write_text("[]")
            _, sc = self.toolkit.resolve("midnight")
            theme = self.apps.zed_apply(sc, look, real)
            data = json.loads(theme.read_text())
            self.assertEqual((data["themes"][0]["name"], data["themes"][0]["appearance"]), ("ZORIA", "dark"))
            self.assertEqual((real / "zed/settings.json").read_text(), original)
            private = (look / "zed/settings.json").read_text()
            self.assertIn('"theme": "ZORIA"', private)
            self.assertIn('"vim_mode": true', private)
            self.assertIn("// mine", private)
            self.assertTrue((look / "zed/keymap.json").is_symlink())
            self.assertTrue((look / "zed/themes/mine.json").is_symlink())
            self.assertIsNone(self.apps.zed_apply(sc, real, real))                 # no private profile (KDE): nothing is touched

    def test_zed_theme_key_is_added_when_missing(self):
        self.assertIn('"theme": "ZORIA"', self.apps.set_zed_theme('{\n  "vim_mode": true\n}\n'))
        self.assertEqual(self.apps.set_zed_theme('{"theme": "Old", "a": 1}'), '{"theme": "ZORIA", "a": 1}')
        nested = '{"languages": {"theme": "x"}, "b": 2}'                          # a nested key of that name is not the theme
        self.assertIn('"languages": {"theme": "x"}', self.apps.set_zed_theme(nested))

    def test_sddm_theme_is_staged_and_synced_only_when_yours(self):
        with tempfile.TemporaryDirectory() as tmp:
            stage = self.sddm.stage("aero", Path(tmp) / "zoria")
            conf = (stage / "theme.conf.user").read_text()
            self.assertIn("layout=card", conf)
            self.assertIn("background=background.png", conf)
            self.assertTrue((stage / "Main.qml").exists() and (stage / "background.png").stat().st_size > 0)
            self.assertIn("layout=console", self.sddm.conf("terminal"))
            self.assertIsNone(self.sddm.sync("midnight", installed=Path(tmp) / "absent"))
            self.assertEqual(self.sddm.sync("terminal", installed=stage), stage / "theme.conf.user")
            self.assertIn("layout=console", (stage / "theme.conf.user").read_text())

    def test_a_test_session_never_repaints_the_real_login_screens(self):
        # every preset a test session applied used to land on /usr/share/sddm/themes/zoria once its files were the
        # user's (2026-12-05); read, not run: a run that failed would repaint the real login screen
        src = (ROOT / "tools/helper/adapters/login.cpp").read_text()
        self.assertIn('getenv("ZORIA_TEST")', src)
        self.assertIn("if (systemWide(installed) || !writable(target)) return \"\";", src)
        self.assertIn("if (systemWide(target) || !writable(target)) return \"\";", src)
        self.assertIn('base["ZORIA_TEST"] = "1"', (ROOT / "tests/privatewl.py").read_text())
        self.assertIn('ZORIA_TEST="1"', (ROOT / "tests/wsession.py").read_text())      # lsession.py is a Wayfire session since labwc went


    def test_every_login_field_can_be_read(self):
        # what you type at the login screen against its field, for every preset (SLAB WORKSPACE once had light on light)
        def lum(h):
            c = [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)]
            c = [x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4 for x in c]
            return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]
        names = subprocess.run([str(ROOT / "bin/zoria-helper"), "adapter", "presets"], capture_output=True, text=True, check=True).stdout.split("\n")
        low = []
        for name in filter(None, names):
            conf = dict(l.split("=", 1) for l in self.sddm.conf(name).splitlines() if "=" in l and not l.startswith("#"))
            a, b = sorted((lum(conf["text"]), lum(conf["field"])))
            if (b + 0.05) / (a + 0.05) < 4.5:
                low.append(f"{name}: {conf['text']} on {conf['field']}")
        self.assertEqual(low, [])


class CompositorSettings(unittest.TestCase):
    def setUp(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import apply, hyprland, wayfire
        from tokens import tokens
        self.apply, self.hyprland, self.wayfire, self.tokens = apply, hyprland, wayfire, tokens

    def test_floating_presets_float_on_hyprland_and_tiling_can_be_switched_off(self):
        text, _ = self.hyprland.render(self.tokens("bsd"), [], ROOT)               # a floating preset
        self.assertIn("windowrule = match:class .*, float on", text)
        text, _ = self.hyprland.render(self.tokens("midnight"), [], ROOT)          # a tiling one
        self.assertNotIn("float on", text)
        t = self.apply.compositor_options(dict(self.tokens("midnight")), {"hyprLayout": "floating", "hyprGapsIn": "3", "hyprAnimations": "false",
                                                                           "hyprFollowMouse": "false", "hyprBlur": "off"}, "hyprland")
        text, _ = self.hyprland.render(t, [], ROOT)
        for line in ("float on", "gaps_in = 3", "follow_mouse = 0"):
            self.assertIn(line, text)
        self.assertRegex(text, r"blur \{\s+enabled = false")
        lua, _ = self.hyprland.render_lua(t, [], ROOT)
        self.assertIn('float = true', lua)
        self.assertIn("animations = { enabled = false }", lua)
        t = self.apply.compositor_options(dict(self.tokens("bsd")), {"hyprLayout": "master"}, "hyprland")
        self.assertIn("layout = master", self.hyprland.render(t, [], ROOT)[0])
        self.assertNotIn("float on", self.hyprland.render(t, [], ROOT)[0])

    def test_the_rings_button_can_be_moved_or_put_away(self):
        def lines(text):
            return [x for x in text.splitlines() if "winmenu-pointer" in x or "BTN_MIDDLE" in x or "mouse:274" in x]
        for ring, wayfire, hypr, lua in (("", "= BTN_MIDDLE", "bind = , mouse:274", 'hl.bind("mouse:274"'),
                                         ("super", "= <super> BTN_MIDDLE", "bind = SUPER, mouse:274", 'hl.bind("SUPER + mouse:274"')):
            t = dict(self.tokens("bsd"), ring=ring)
            self.assertTrue(any(wayfire in x for x in lines(self.wayfire.render(t, [], ROOT)[0])), ring)
            self.assertTrue(any(hypr in x for x in lines(self.hyprland.render(t, [], ROOT)[0])), ring)
            self.assertTrue(any(lua in x for x in lines(self.hyprland.render_lua(t, [], ROOT)[0])), ring)
        t = dict(self.tokens("bsd"), ring="off")
        for text in (self.wayfire.render(t, [], ROOT)[0], self.hyprland.render(t, [], ROOT)[0], self.hyprland.render_lua(t, [], ROOT)[0]):
            self.assertEqual(lines(text), [])

    def test_wayfire_settings_reach_only_wayfire(self):
        o = {"wfTiling": "on", "wfWobbly": "true", "wfAnimations": "false", "hyprLayout": "floating"}
        t = self.apply.compositor_options(dict(self.tokens("bsd")), o, "wayfire")
        text, _ = self.wayfire.render(t, [], ROOT)
        self.assertIn("[simple-tile]", text)
        self.assertIn("wobbly", text.split("plugins = ")[1].split("\n")[0].split())
        self.assertIn("open_animation = none", text)
        same = self.apply.compositor_options(dict(self.tokens("bsd")), o, "hyprland")
        self.assertNotIn("wf.plugins", same)


class WebApps(unittest.TestCase):
    def test_add_list_remove(self):
        import shutil
        if not shutil.which("firefox"):
            self.skipTest("needs firefox")
        subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True)
        with tempfile.TemporaryDirectory() as tmp:
            env = {**os.environ, "XDG_DATA_HOME": tmp, "ZORIA_WEBAPP_BROWSER": "firefox", "ZORIA_WEBAPP_ICON": "0"}   # no network in a test

            def webapp(*args):
                return subprocess.run([str(ROOT / "bin/zoria-helper"), "webapp", *args], env=env, capture_output=True, text=True)
            added = webapp("add", "My", "Notes", "example.org/notes")
            self.assertEqual(added.returncode, 0, added.stderr)
            text = Path(added.stdout.strip()).read_text()
            self.assertIn("Name=My Notes", text)
            self.assertIn("https://example.org/notes", text)
            self.assertIn("--profile", text)                                       # Firefox: a browser profile of its own
            self.assertTrue((Path(tmp) / "zoria/webapps/my-notes/chrome/userChrome.css").exists())
            self.assertEqual(webapp("list").stdout, "My Notes\thttps://example.org/notes\n")
            webapp("add", "Coded", "example.org/a%20b%u")                       # % is a field code in Exec: written twice
            self.assertIn("https://example.org/a%%20b%%u", next(ln for p in (Path(tmp) / "applications").glob("*coded*") for ln in p.read_text().splitlines() if ln.startswith("Exec=")))
            webapp("remove", "Coded")
            self.assertNotEqual(webapp("add", "x", "http://a.b/$(rm -rf)").returncode, 0)
            self.assertEqual(webapp("rm", "My Notes").returncode, 0)
            self.assertEqual(webapp("list").stdout, "")
            self.assertFalse((Path(tmp) / "zoria/webapps/my-notes").exists())


class DefaultPreset(unittest.TestCase):
    """STANDARD is the ordinary desktop and the preset assumed when none was chosen; MAXIMALIST has a frame of its own."""
    def setUp(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))

    def test_every_built_in_preset_has_a_frame_a_scheme_and_a_lock_screen(self):
        import apply, lock, toolkit
        from tokens import tokens
        for name in presets.names():
            key = apply.tokens_key(name)
            self.assertEqual(tokens(name)["border.width"] >= 0, True, name)
            self.assertIn("window", toolkit.resolve(name)[1], name)
            self.assertTrue(lock.render(name), name)
            self.assertTrue(key)

    def test_maximalist_bundle_is_its_own(self):
        b = presets.bundle("MAXIMALIST")
        self.assertEqual((b["theme.bg"], b["config.surfaceStyle"], b["theme.accent"]), ("#050505", "hud", "#f0f0f0"))     # PRESETS D27: the monochrome HUD
        self.assertNotEqual(b, presets.bundle("FRUTIGER"))

    def test_standard_is_complete_and_first(self):
        self.assertEqual(presets.names()[0], "STANDARD")
        b = presets.bundle("standard")
        self.assertEqual((b["config.barPosition"], b["config.barStyle"], b["config.launcherStyle"]), ("bottom", "taskbar", "menu"))
        from tokens import tokens
        t = tokens("STANDARD")
        self.assertEqual((t["win.default"], t["titlebar"]["height"], t["buttons.layout"]), ("floating", 32, "icon:minimize,maximize,close"))
        self.assertEqual(b["config.terminalPalette"], "shell")          # its console follows the desktop (no palette of its own)

    def test_standard_is_what_a_fresh_install_starts_on(self):
        import shutil
        if not (shutil.which("qs") and (shutil.which("Hyprland") or shutil.which("wayfire"))):
            self.skipTest("needs qs and a compositor")
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            r = run(home)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertEqual((home / ".config/zoria/preset").read_text().strip(), "standard")
            state = next((home / ".local/state/zoria/native/quickshell/by-shell").glob("*/settings.json"))
            self.assertEqual(json.loads(state.read_text())["config.presetName"], "STANDARD")


class HyprlandPlugins(unittest.TestCase):
    """Title bars on Hyprland: the plugins built by scripts/build-hyprland-plugins.sh are loaded by the generated part."""
    def setUp(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import hyprland
        from tokens import tokens
        self.hyprland, self.tokens = hyprland, tokens
        self.tmp = tempfile.TemporaryDirectory()
        self.old = os.environ.get("ZORIA_HYPR_PLUGINS")
        os.environ["ZORIA_HYPR_PLUGINS"] = self.tmp.name

    def tearDown(self):
        if self.old is None:
            os.environ.pop("ZORIA_HYPR_PLUGINS", None)
        else:
            os.environ["ZORIA_HYPR_PLUGINS"] = self.old
        self.tmp.cleanup()

    def test_nothing_is_loaded_until_a_plugin_is_built(self):
        conf, log = self.hyprland.render(self.tokens("standard"), [], ROOT)
        self.assertNotIn("plugin = ", conf)
        self.assertTrue(any("build-hyprland-plugins.sh" in l for l in log))
        lua, log = self.hyprland.render_lua(self.tokens("standard"), [], ROOT)
        self.assertNotIn("hl.plugin.load", lua)
        self.assertTrue(any("build-hyprland-plugins.sh" in l for l in log))

    def test_a_built_plugin_is_loaded_only_by_presets_with_a_title_bar(self):
        so = Path(self.tmp.name) / "hyprbars.so"
        so.write_bytes(b"")
        conf, _ = self.hyprland.render(self.tokens("standard"), [], ROOT)
        self.assertIn(f"plugin = {so}", conf)
        self.assertRegex(conf, r"hyprbars-button = rgba\(1b1e24ff\), \d+, \u2715, hyprctl dispatch killactive, rgba\(a9a597ff\)")
        lua, _ = self.hyprland.render_lua(self.tokens("standard"), [], ROOT)
        self.assertIn(f'zoria_plugin("{so}", "hyprbars") and hl.plugin.hyprbars then', lua)   # configured only once it loaded
        self.assertIn("pcall(hl.plugin.load, path)", lua)                              # 0.57: one built for another build is refused
        self.assertEqual(lua.count("hl.plugin.hyprbars.add_button("), 3)
        self.assertIn("hl.dsp.window.close()", lua)
        self.assertLess(lua.index(f'zoria_plugin("{so}"'), lua.index("hyprbars = {"))    # loaded before it is configured
        for bare in ("midnight", "rio"):                                               # no title bar: no plugin
            self.assertNotIn("plugin = ", self.hyprland.render(self.tokens(bare), [], ROOT)[0])
            self.assertNotIn("hl.plugin.load", self.hyprland.render_lua(self.tokens(bare), [], ROOT)[0])

    def test_a_plugin_built_for_another_hyprland_is_left_out(self):
        import shutil
        if not shutil.which("Hyprland"):
            self.skipTest("needs Hyprland")
        (Path(self.tmp.name) / "hyprbars.so").write_bytes(b"")
        (Path(self.tmp.name) / "built-for").write_text("0" * 40 + "\n")
        self.assertNotIn("plugin = ", self.hyprland.render(self.tokens("standard"), [], ROOT)[0])


class WayfireDesktops(unittest.TestCase):
    def setUp(self):
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import apply, wayfire
        from tokens import tokens
        self.apply, self.wayfire, self.tokens = apply, wayfire, tokens

    def grid(self, text):
        import re
        return int(re.search(r"^vwidth = (\d+)", text, re.M).group(1)), int(re.search(r"^vheight = (\d+)", text, re.M).group(1))

    def test_as_many_desktops_as_the_preset_names(self):
        self.assertEqual(self.grid(self.wayfire.render(self.tokens("standard"), [], ROOT)[0]), (2, 2))      # 4
        # no look names a grid of its own any more: the token is given by hand
        column = dict(self.tokens("nextstep"), grid=[1, 4])
        self.assertEqual(self.grid(self.wayfire.render(column, [], ROOT)[0]), (1, 4))                       # its own column
        self.assertIn("binding_down = <super> KEY_PAGEDOWN", self.wayfire.render(column, [], ROOT)[0])

    def test_the_count_set_in_settings_decides(self):
        with tempfile.TemporaryDirectory() as tmp:
            os.environ["ZORIA_BASE_CONFIG_HOME"] = tmp
            try:
                (Path(tmp) / "zoria").mkdir()
                (Path(tmp) / "zoria/input.json").write_text(json.dumps({"desktops": 6}))
                column = dict(self.tokens("nextstep"), grid=[1, 4])              # a grid of the look's own gives way too
                for preset, t in (("standard", self.tokens("standard")), ("a column", column), ("midnight", self.tokens("midnight"))):
                    text = self.wayfire.render(self.apply.with_options(t, "wayfire"), [], ROOT)[0]
                    self.assertEqual(self.grid(text), (6, 1), preset)
                    self.assertIn("binding_6 = <super> KEY_6", text)
                    self.assertNotIn("binding_7 = <super> KEY_7", text)
            finally:
                os.environ.pop("ZORIA_BASE_CONFIG_HOME", None)


class PacmanHookTests(unittest.TestCase):
    """integrations/pacman/zoria-hyprland-plugins.hook: staged by the installer, printed as a root command, never run here."""

    def staged(self, home):
        import installer
        old = {k: os.environ.get(k) for k in ("XDG_CACHE_HOME",)}
        os.environ["XDG_CACHE_HOME"] = str(home / ".cache")
        try:
            return installer.stage_hook().read_text()
        finally:
            for k, v in old.items():
                os.environ.pop(k, None) if v is None else os.environ.__setitem__(k, v)

    def test_the_hook_names_hyprland_and_this_checkout(self):
        import getpass
        with tempfile.TemporaryDirectory() as tmp:
            text = self.staged(Path(tmp))
        self.assertNotIn("@USER@", text)
        self.assertNotIn("@ROOT@", text)
        self.assertIn("Target = hyprland", text)
        self.assertIn("When = PostTransaction", text)
        self.assertIn(f"runuser -l {getpass.getuser()} -s /bin/sh ", text)          # sh, whatever the login shell is
        self.assertIn(f"'{ROOT}/scripts/build-hyprland-plugins.sh' --if-stale", text)

    def test_the_command_it_runs_works_as_the_user(self):
        """The string runuser hands to the user's shell, run as this user with a fake Hyprland: it must reach the script,
        background itself and write the log (a never-built checkout only reports and leaves everything alone)."""
        import shlex
        import time
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            exec_line = next(l for l in self.staged(home).splitlines() if l.startswith("Exec = "))
            words = shlex.split(exec_line[len("Exec = "):])                 # pacman splits Exec the same way: quotes kept together
            self.assertEqual(words[:6], ["/usr/bin/runuser", "-l", words[2], "-s", "/bin/sh", "-c"])
            fake = home / "bin"
            fake.mkdir()
            (fake / "Hyprland").write_text("#!/bin/sh\necho 'Hyprland at commit " + "a" * 40 + " x'\n")
            (fake / "Hyprland").chmod(0o755)
            env = {"HOME": str(home), "PATH": f"{fake}:{os.environ['PATH']}", "XDG_DATA_HOME": str(home / "data")}
            r = subprocess.run(["sh", "-c", words[6]], env=env, capture_output=True, text=True, timeout=20)
            self.assertEqual(r.returncode, 0, r.stderr)
            log = home / ".cache/zoria/hyprland-plugins-rebuild.log"
            for _ in range(50):
                if log.exists() and log.read_text():
                    break
                time.sleep(0.1)
            self.assertIn("never built here", log.read_text())

    def test_installer_prints_it_for_hyprland_only(self):
        import installer
        with tempfile.TemporaryDirectory() as tmp:
            os.environ["XDG_CACHE_HOME"] = tmp
            try:
                hypr, _ = installer.root_commands([], [], ["hyprland"])
                wayfire, _ = installer.root_commands([], [], ["wayfire"])
            finally:
                os.environ.pop("XDG_CACHE_HOME", None)
        hook = [c for c in hypr if installer.HOOK in c]
        if __import__("shutil").which("pacman"):
            self.assertEqual(len(hook), 1)
            self.assertEqual(hook[0][:3], ["sudo", "install", "-Dm644"])
        self.assertFalse([c for c in wayfire if installer.HOOK in c])

    def test_the_pad_wake_rule_is_a_root_command_only_when_asked(self):
        import installer
        with tempfile.TemporaryDirectory() as tmp:
            os.environ["XDG_CACHE_HOME"] = tmp
            try:
                plain, _ = installer.root_commands([], [], ["wayfire"])
                wake, _ = installer.root_commands([], [], ["wayfire"], pad_wake=True)
            finally:
                os.environ.pop("XDG_CACHE_HOME", None)
        self.assertEqual(installer.PAD_WAKE_RULE, "/etc/udev/rules.d/70-zoria-pad-wake.rules")
        self.assertFalse([c for c in plain if installer.PAD_WAKE_RULE in c or "udevadm" in c])
        if Path("/usr/lib/udev/rules.d/70-zoria-pad-wake.rules").exists():
            self.skipTest("a package brought the rule")
        rule = [c for c in wake if installer.PAD_WAKE_RULE in c]
        self.assertEqual(rule, [["sudo", "install", "-Dm644", str(ROOT / "integrations/udev/70-zoria-pad-wake.rules"), installer.PAD_WAKE_RULE]])
        self.assertIn(["sudo", "udevadm", "control", "--reload"], wake)
        self.assertLess(wake.index(rule[0]), wake.index(["sudo", "udevadm", "control", "--reload"]))


if __name__ == "__main__":
    unittest.main()
