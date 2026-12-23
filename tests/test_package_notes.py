#!/usr/bin/env python3
"""What the package prints after an install or upgrade (packaging/arch/zoria.install): every file under /etc that an
earlier name (revish, zaiac) left, with the root command for it, on a pretend root (ZORIA_INSTALL_ROOT). The script
changes nothing itself. The PKGBUILD keeps greetd's and the setup's earlier command names as links."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def notes(root, what="post_upgrade"):
    script = f'. "{ROOT}/packaging/arch/zoria.install"; {what}'
    return subprocess.run(["sh", "-c", script], env={"PATH": "/usr/bin:/bin", "ZORIA_INSTALL_ROOT": str(root)},
                          capture_output=True, text=True, check=True).stdout


class PackageNotes(unittest.TestCase):
    def test_a_clean_machine_hears_only_about_the_setup(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = notes(tmp, "post_install")
            self.assertNotIn("sudo", out)
            self.assertIn("run zoria-setup, as yourself", out)
            for old in ("revish", "zaiac"):                                    # nobody but the author ever had those
                self.assertNotIn(old, out)
            self.assertEqual(notes(tmp), "", "an upgrade of a clean machine says nothing")

    def test_what_zaiac_left_under_etc_is_named_with_its_command(self):
        with tempfile.TemporaryDirectory() as tmp:
            r = Path(tmp)
            for f, text in {"etc/sddm.conf.d/zz-zaiac.conf": "[Theme]\nCurrent=zaiac\n",
                            "etc/pacman.d/hooks/zaiac-hyprland-plugins.hook": "",
                            "etc/udev/rules.d/70-zaiac-pad-wake.rules": "",
                            "etc/zaiac/greeter.conf": "accent=#fff\n",
                            "etc/greetd/config.toml": '[default_session]\ncommand = "/usr/share/zaiac/greeter/start.sh"\nuser = "greeter"\n'}.items():
                (r / f).parent.mkdir(parents=True, exist_ok=True)
                (r / f).write_text(text)
            out = notes(r)
            for line in ("Current=zoria", "sudo mv /etc/sddm.conf.d/zz-zaiac.conf /etc/sddm.conf.d/zz-zaiac.conf.old",
                         "sudo mv /etc/pacman.d/hooks/zaiac-hyprland-plugins.hook", "sudo mv /etc/udev/rules.d/70-zaiac-pad-wake.rules",
                         "sudo mv /etc/zaiac /etc/zoria", "/etc/greetd/config.toml"):
                self.assertIn(line, out)
            self.assertEqual((r / "etc/zaiac/greeter.conf").read_text(), "accent=#fff\n")       # nothing moved
            # the sed it prints puts greetd right
            cfg = (r / "etc/greetd/config.toml")
            sed = next(ln.split("sudo ", 1)[1].split("   #")[0] for ln in out.splitlines() if "greetd/config.toml" in ln)
            subprocess.run(["sh", "-c", sed.replace("/etc/greetd/config.toml", str(cfg))], check=True)
            self.assertIn('command = "zoria-greeter"', cfg.read_text())

    def test_a_greetd_naming_the_command_needs_nothing_and_etc_zoria_is_kept(self):
        with tempfile.TemporaryDirectory() as tmp:
            r = Path(tmp)
            (r / "etc/greetd").mkdir(parents=True)
            (r / "etc/greetd/config.toml").write_text('[default_session]\ncommand = "zaiac-greeter"\n')
            (r / "etc/zoria").mkdir()
            (r / "etc/revish").mkdir()
            out = notes(r)
            self.assertNotIn("greetd", out)
            self.assertIn("sudo mv /etc/revish /etc/revish.old", out)
            self.assertNotIn("/etc/revish /etc/zoria", out)

    def test_an_upgrade_leaves_the_login_look_to_its_user(self):
        """Every upgrade gave the login picture and colours back to root, in STANDARD's look: SDDM followed no preset after it (2026-12-22)."""
        with tempfile.TemporaryDirectory() as tmp:
            theme = Path(tmp) / "usr/share/sddm/themes/zoria"
            theme.mkdir(parents=True)
            names = ("theme.conf.user", "background.png")
            for n in names:
                (theme / n).write_text("mine " + n)
            kept = {n: (theme / n).stat().st_mtime_ns for n in names}
            self.assertEqual(notes(tmp, "pre_upgrade"), "")
            for n in names:                                                   # what pacman does in between
                (theme / n).unlink()
                (theme / n).write_text("the package's")
            notes(tmp)
            for n in names:
                self.assertEqual((theme / n).read_text(), "mine " + n)
                self.assertEqual((theme / n).stat().st_mtime_ns, kept[n])
            self.assertEqual(sorted(p.name for p in theme.iterdir()), sorted(names))
            notes(tmp)                                                        # nothing put aside: nothing changed
            self.assertEqual((theme / names[0]).read_text(), "mine " + names[0])

    def test_a_login_look_that_is_roots_or_absent_is_the_packages(self):
        text = (ROOT / "packaging/arch/zoria.install").read_text()
        self.assertIn('[ "$(stat -c %u "$t/$n")" != 0 ]', text)
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(notes(tmp, "pre_upgrade"), "")
            notes(tmp)
            self.assertFalse((Path(tmp) / "usr").exists())

    def test_the_earlier_command_names_stay_as_links(self):
        pkgbuild = (ROOT / "packaging/arch/PKGBUILD").read_text()
        for old, new in (("zaiac-greeter", "zoria-greeter"), ("revish-greeter", "zoria-greeter"), ("zaiac-setup", "zoria-setup"),
                         ("revish-setup", "zoria-setup"), ("zaiac", "zoria"), ("revish", "zoria")):
            self.assertIn(f'ln -s {new} "$pkgdir/usr/bin/{old}"', pkgbuild)


if __name__ == "__main__":
    unittest.main()
