import importlib
import importlib.util
import sys
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tests/shim"))
def module(name):                 # the stand-ins in tests/shim, which call bin/revish-helper
    return importlib.import_module(name.replace("-","_"))

class MigrationTests(unittest.TestCase):
    def test_remove_only_project_keys(self):
        m=module("remove-kde-integration")
        original="[Plugins]\ngits-shortcutsEnabled=true\nblurEnabled=true\n[ModifierOnlyShortcuts]\nMeta=gits-launcher\nAlt=keep\n[org.kde.kdecoration2]\ntheme=PersonalTheme\n"
        clean=m.clean(original,"kwinrc")
        self.assertNotIn("gits-",clean)
        self.assertNotIn("Meta=",clean)
        self.assertIn("blurEnabled=true",clean)
        self.assertIn("theme=PersonalTheme",clean)
        self.assertIn("Alt=keep",clean)

    def test_gloam_copied_home_defaults_only(self):
        # bin/revish-gloam (tools/apps/gloam.cpp) repairs a copied account's library folders, keeping the custom ones
        import subprocess
        built=subprocess.run(["sh",str(ROOT/"scripts/build-apps.sh"),"--if-stale","--only","gloam"],capture_output=True,text=True)
        if built.returncode!=0 or not (ROOT/"bin/revish-gloam").exists():
            self.skipTest("revish-gloam cannot be built here: "+built.stderr[-200:])
        with tempfile.TemporaryDirectory() as tmp:          # no user-dirs.dirs: the defaults are ~/Videos, ~/Music, ~/Pictures
            out=subprocess.run([str(ROOT/"bin/revish-gloam"),"--debug-roots",json.dumps({"video":["/home/nonexistent-legacy-user/Videos","/mnt/my-media"],"music":["~/Albums"]})],
                               capture_output=True,text=True,env={**os.environ,"XDG_CONFIG_HOME":tmp},check=True).stdout
        roots=json.loads(out)
        self.assertEqual(roots["video"][0],str(Path.home()/"Videos"))
        self.assertEqual(roots["video"][1],"/mnt/my-media")
        self.assertEqual(roots["music"][0],str(Path.home()/"Albums"))

    def test_every_prompt_follows_the_preset_in_the_labwc_profile(self):
        # fish, zsh and bash: labwc's session reads its profile as XDG_CONFIG_HOME / ZDOTDIR / PROMPT_COMMAND.
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ,{"XDG_CONFIG_HOME":tmp,"REVISH_BASE_CONFIG_HOME":tmp,"REVISH_LABWC_CONFIG":tmp+"/labwc","REVISH_COMPOSITOR":"labwc"}):
            m=module("labwc-config")
            profile=Path(tmp)/"revish/profiles/labwc"
            m.follow_theme("MS-DOS")
            self.assertIn("C:%s>",(profile/"fish/conf.d/revish-prompt.fish").read_text())
            self.assertIn("C:",(profile/"revish/bash-prompt.bash").read_text())
            self.assertTrue((profile/"zsh/revish-prompt.zsh").exists())
            m.follow_theme("IBM 3270")
            self.assertIn("===> ",(profile/"fish/conf.d/revish-prompt.fish").read_text())
            self.assertIn("===> ",(profile/"revish/bash-prompt.bash").read_text())
            m.follow_theme("GRAPHITE FLOW")                    # a preset without a prompt of its own: no stale fish prompt left behind
            self.assertFalse((profile/"fish/conf.d/revish-prompt.fish").exists())
            self.assertNotIn("===> ",(profile/"revish/bash-prompt.bash").read_text())
            self.assertIn("revish",(profile/"gtk-3.0/gtk.css").read_text())        # GTK reads the profile: it follows too
            m.follow_theme("GRAPHITE FLOW",{"bg":"#101820","fg":"#E8E0D0","accent":"#D07040"})   # a colour pack / the wallpaper
            self.assertIn("#d07040",(profile/"gtk-4.0/gtk.css").read_text().lower())
            self.assertIn("d07040",(Path(tmp)/"revish/hyprlock.conf").read_text().lower())
            m.follow_theme("GRAPHITE FLOW")                    # the preset again: its own colours
            self.assertNotIn("#d07040",(profile/"gtk-4.0/gtk.css").read_text().lower())

    def test_a_real_login_finds_the_configuration_through_the_profile(self):
        # labwc reads `environment` (which points XDG_CONFIG_HOME at the session profile) before rc.xml and autostart:
        # those must be found there too, or a login with no -C starts a bare labwc without the shell.
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ,{"XDG_CONFIG_HOME":tmp,"REVISH_BASE_CONFIG_HOME":tmp,"REVISH_LABWC_CONFIG":tmp+"/labwc","REVISH_COMPOSITOR":"test"}):
            m=module("labwc-config")
            m.update({"theme":"PROGMAN","layouts":""})
            env=dict(line.split("=",1) for line in (Path(tmp)/"labwc/environment").read_text().splitlines())
            profile=Path(env["XDG_CONFIG_HOME"])
            self.assertTrue((profile/"labwc/rc.xml").is_file())
            self.assertEqual((profile/"labwc").resolve(),(Path(tmp)/"labwc").resolve())
            self.assertNotIn("XKB_DEFAULT_LAYOUT",env)                      # empty: labwc's own default, not an empty layout
            menu=(Path(tmp)/"labwc/menu.xml").read_text()
            self.assertIn("Run...",menu)                                     # the preset's own desktop menu, found by its key

    def test_config_shortcuts_escape_and_decorations(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ,{"XDG_CONFIG_HOME":tmp,"REVISH_BASE_CONFIG_HOME":tmp,"REVISH_LABWC_CONFIG":tmp+"/labwc","REVISH_COMPOSITOR":"test"}):
            m=module("labwc-config")
            state=m.update({"theme":"AERO","shortcuts":[{"key":"Meta+Shift+X","action":"cmd:printf '<test>'"}]})
            tree=ET.parse(Path(tmp)/"labwc/rc.xml")
            binding=tree.find("./keyboard/keybind[@key='W-S-x']/action")           # labwc compares keysyms without case
            self.assertIsNotNone(tree.find("./keyboard/keybind[@key='A-Tab']/action[@name='NextWindow']"))
            self.assertIsNotNone(tree.find("./keyboard/keybind[@key='XF86AudioMute']"))        # the shared key table
            self.assertEqual(tree.findtext("./libinput/device/accelProfile"), "flat")
            self.assertIn("<test>",binding.get("command"))
            self.assertEqual(tree.findtext("./theme/cornerRadius"),"8")
            self.assertEqual(tree.findtext("./windowRules/windowRule/skipTaskbar"), "no")
            self.assertEqual(tree.findtext("./windowRules/windowRule/skipWindowSwitcher"), "no")
            self.assertIn("SplitVertical",(Path(tmp)/"labwc/themerc-override").read_text())
            m.update({"theme":"NEXTSTEP"})
            self.assertEqual(ET.parse(Path(tmp)/"labwc/rc.xml").findtext("./theme/cornerRadius"),"0")
            self.assertEqual(ET.parse(Path(tmp)/"labwc/rc.xml").findtext("./windowRules/windowRule/skipTaskbar"), "yes")
            self.assertTrue((Path(tmp)/"revish/profiles/labwc/qt6ct/colors/revish.conf").exists())
            m.update({"theme":"AERO","frameScale":150})
            self.assertEqual(ET.parse(Path(tmp)/"labwc/rc.xml").findtext("./theme/cornerRadius"),"12")
            override=(Path(tmp)/"labwc/themerc-override").read_text()
            self.assertIn("window.button.height: 44",override)
            self.assertIn("window.button.width: 50",override)

if __name__=="__main__":unittest.main()
