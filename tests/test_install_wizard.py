"""install.sh's questions (the compositors, the look, optional software, what ZORIA's features use, the author's other
programs from GitHub) and the plan it shows. Run with --plan: nothing is installed, downloaded or changed; the packages
"on this computer" and GitHub's answers are stand-ins (ZORIA_INSTALL_INSTALLED, tests/fixtures/github).

The second half keeps the first deployment's faults fixed (2026-12-05): names glued across categories, a feature picked
by its number that was another one, hints that named a range that was not there, descriptions cut off, a setup that
went on after pacman had failed, a login screen without ZORIA's entries, a silent build."""
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EVERY = {"hyprland", "wayfire", "alacritty", "foot", "kitty", "nemo", "dolphin", "thunar", "pcmanfm-qt", "firefox", "chromium", "mpv", "yt-dlp",
         "imv", "qemu-full", "libvirt", "virt-manager", "dnsmasq", "edk2-ovmf", "podman", "docker", "distrobox", "llama-cpp", "sddm", "greetd"}


class Wizard(unittest.TestCase):
    PART_PACKAGES = " fuse3 fish mpv qt6-webengine bubblewrap layer-shell-qt libvterm"     # what ZORIA's parts need (install --parts), here unless a test says
    PIN_PACKAGES = " cmake ninja gcc pkgconf qt6-shadertools spirv-tools wayland-protocols cli11 vulkan-headers git"   # building the pinned Quickshell

    def run_(self, answers, installed="quickshell hyprland", args=("--plan",), dmi="Some Laptop", parts_need=True, config=None):
        installed += (self.PART_PACKAGES if parts_need else "") + self.PIN_PACKAGES
        with tempfile.TemporaryDirectory() as tmp:
            a = Path(tmp) / "answers"
            a.write_text("\n".join(answers) + "\n")
            rc = Path(tmp) / "bin/rc"                                  # rc as if installed, whatever this computer has
            rc.parent.mkdir()
            rc.write_text("#!/bin/sh\n")
            rc.chmod(0o755)
            env = dict(os.environ, ZORIA_INSTALL_ANSWERS=str(a), ZORIA_INSTALL_INSTALLED=installed, ZORIA_INSTALL_GITHUB=str(ROOT / "tests/fixtures/github"),
                       ZORIA_DMI=dmi, NO_COLOR="1", XDG_CACHE_HOME=str(Path(tmp) / "cache"), PATH=f"{rc.parent}:{os.environ['PATH']}",
                       ZORIA_BASE_CONFIG_HOME=str(config or Path(tmp) / "config"), ZORIA_QS_PREFIX=str(Path(tmp) / "no-pinned-build"))
            r = subprocess.run(["sh", str(ROOT / "install.sh"), *args], env=env, capture_output=True, text=True, timeout=120, stdin=subprocess.DEVNULL)
            self.assertFalse((Path(tmp) / "cache/zoria/install").exists(), "--plan downloads nothing")
            self.assertEqual(r.returncode, 0, r.stderr[-400:])
            return r.stdout

    # the answers, in order: compositors, look, interface (desktop or CART first), terminals, file managers, browsers,
    # media, virtual machines, containers, local AI, login screen, ZORIA's own, ZORIA's parts (numbers switch them),
    # GitHub (y/n), which programs
    QUIET = ["", "", "", "", "", "", "", "", "", "", "", "", "", "n"]

    def plan(self, out):
        return out[out.index("The plan"):]

    def packages(self, out):
        line = next(ln for ln in self.plan(out).splitlines() if "pacman -S" in ln)
        return line.split("--needed ")[1].split()

    def test_sddm_package_and_theme_are_separate(self):
        def selection(choice):
            return self.QUIET[:10] + [choice] + self.QUIET[11:]
        package = self.run_(selection("1"))
        self.assertEqual(self.packages(package), ["sddm"])
        self.assertNotIn("SDDM theme", self.plan(package))
        theme = self.run_(selection("3"))
        self.assertEqual(self.packages(theme), ["sddm"])
        self.assertIn("ZORIA · STANDARD for all users", self.plan(theme))
        self.assertEqual(self.packages(self.run_(selection("1 3"))), ["sddm"])

    def test_sddm_flag_in_plan_with_existing_manager(self):
        out = self.run_(self.QUIET, installed="quickshell wayfire sddm",
                        args=("--plan", "--sddm", "--preset", "WONDERLAND"))
        self.assertIn("nothing to add", self.plan(out))
        self.assertIn("ZORIA · WONDERLAND for all users", self.plan(out))

    def test_all_compositors_means_the_last_one_too(self):
        """"a" at the first question: Wayfire, the last of the list, gets its session file as Hyprland does"""
        both, one = self.run_(["a"] + self.QUIET[1:]), self.run_(["1 2"] + self.QUIET[1:])
        self.assertIn("wayfire", self.plan(one))
        self.assertEqual(self.plan(both), self.plan(one))

    def test_sddm_only_plan_uses_active_preset(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp) / "zoria"
            cfg.mkdir()
            (cfg / "preset").write_text("attache")
            env = dict(os.environ, ZORIA_BASE_CONFIG_HOME=tmp, ZORIA_TEST="1")
            r = subprocess.run(["sh", ROOT / "install.sh", "--sddm-only", "--plan"], env=env,
                               text=True, capture_output=True, check=True)
            self.assertIn("attache", r.stdout)
            self.assertIn("--plan: nothing was changed.", r.stdout)
            self.assertNotIn("Compositors", r.stdout)

    def test_nothing_chosen_is_a_plan_with_nothing_to_add(self):
        plan = self.plan(self.run_(self.QUIET))
        self.assertIn("nothing to add", plan)
        self.assertIn("the look: STANDARD", plan)
        self.assertNotIn("pacman -U", plan)
        self.assertIn("--plan: nothing was changed.", plan)

    def test_at_least_one_compositor_and_labwc_is_not_offered(self):
        out = self.run_(["", "9", "1 2"] + self.QUIET[1:], installed="quickshell")
        self.assertEqual(out.count("ZORIA needs one of them."), 1)                # none picked and none here
        self.assertIn("not in the list: 9 (there are 2)", out)                     # a number that is no compositor: asked again
        self.assertNotIn("labwc", out)                                             # dropped on 2026-12-16 (ROADMAP 184)
        plan = self.plan(out)
        self.assertEqual(self.packages(out), ["hyprland", "wayfire"])
        self.assertIn("a ZORIA entry for: hyprland wayfire", plan)                # the login screen gets its entries
        here = self.plan(self.run_(self.QUIET, installed="quickshell hyprland labwc"))
        self.assertIn("a ZORIA entry for: hyprland", here)                        # a labwc that is here gets no entry
        self.assertNotIn("labwc", here)

    def test_what_is_picked_and_missing_is_in_one_command(self):
        answers = ["2", "3", "", "1 2", "1", "", "1", "1 2 3", "", "1", "", "", "", "n"]
        out = self.run_(answers, installed="quickshell hyprland alacritty mpv")
        self.assertEqual(self.packages(out), ["wayfire", "foot", "nemo", "qemu-full", "libvirt", "virt-manager", "llama-cpp"])   # not alacritty, not mpv: here already
        self.assertIn("the look: CARBON", self.plan(out))

    # ---- the first deployment's faults
    def test_many_categories_make_one_list_of_whole_names(self):
        # "a" in one group and numbers in the next was what glued nemo+mpv and imv+podman into one word
        answers = ["2", "", "", "a", "1", "", "a", "", "1", "a", "a", "", "", "n"]
        got = self.packages(self.run_(answers, installed="quickshell hyprland fuse3 fish qt6-webengine bubblewrap layer-shell-qt libvterm", parts_need=False))
        self.assertEqual(got, ["wayfire", "alacritty", "foot", "kitty", "nemo", "mpv", "yt-dlp", "imv", "podman", "llama-cpp", "sddm", "greetd"])
        everything = self.packages(self.run_(["a", "", ""] + ["a"] * 8 + ["", "", "n"], installed="quickshell", parts_need=False))
        want = EVERY | set(self.PART_PACKAGES.split())                             # the parts' own (full) with them, mpv once
        self.assertEqual(set(everything), want)                                    # every name whole: none is two names run together
        self.assertEqual(len(everything), len(want))                               # and each once

    def test_a_feature_picked_by_its_number_is_the_one_installed(self):
        # an entry of two packages (tesseract and its data) used to shift every number after it by one
        out = self.run_(self.QUIET)
        section = out[out.index("5. What ZORIA's own features use"):out.index("6. Parts of ZORIA")]
        number = {}
        for ln in section.splitlines():
            parts = ln.split()
            if len(parts) > 1 and parts[0].isdigit():
                number[parts[1]] = parts[0]
        self.assertLess(int(number["tesseract"]), int(number["snapper"]))
        answers = self.QUIET[:11] + [" ".join((number["power-profiles-daemon"], number["tesseract"], number["snapper"])), "", "n"]
        self.assertEqual(self.packages(self.run_(answers)), ["power-profiles-daemon", "tesseract", "tesseract-data-eng", "snapper"])
        # what a question above already covered is not asked again here
        self.assertNotRegex(section, r"(?m)^\s+\d+\s+(nemo|mpv|sddm|labwc)\s")
        self.assertIn(f"numbers from 1 to {len(number)} ", section)

    def test_the_hint_names_the_real_range_and_a_wrong_number_asks_again(self):
        out = self.run_(["", "", "", "5", "2"] + self.QUIET[4:])
        for hint in ("numbers from 1 to 3 (for example: 1 3)", "numbers from 1 to 4 (for example: 1 4)", "numbers from 1 to 5 (for example: 1 5)",
                     "numbers from 1 to 2 (for example: 1 2)", "1 to take it, Enter = no:"):
            self.assertIn(hint, out)
        self.assertRegex(out, r"a number from 1 to \d+, Enter = STANDARD:")         # as many as there are looks (REDLINE made 25)
        self.assertNotIn("numbers (1 3)", out)
        self.assertIn("not in the list: 5 (there are 3)", out)                     # terminals: there are three
        self.assertEqual(self.packages(out), ["foot"])
        self.assertIn("a number from 1 to 31, Enter = STANDARD:", self.run_(self.QUIET, dmi="ThinkPad T42"))     # with the three for that laptop (27 looks since DAWNWATCH and MIASMA)

    def test_a_looks_description_is_wrapped_not_cut(self):
        about = json.loads((ROOT / "presets/standard.json").read_text())["about"]
        self.assertGreater(len(about), 110)
        out = self.run_(self.QUIET)
        block = out[out.index("   1  STANDARD\n") + len("   1  STANDARD\n"):out.index("   2    WARDEN")]
        self.assertEqual(" ".join(block.split()), " ".join(about.split()))         # all of it
        self.assertGreater(len(block.splitlines()), 1)                             # on more than one line
        self.assertTrue(all(len(ln) <= 100 for ln in block.splitlines()))

    def test_a_failed_transaction_stops_the_installer(self):
        text = (ROOT / "install.sh").read_text()
        self.assertIn('sudo pacman -S --needed "$@" </dev/tty || stop "pacman did not install the packages."', text)
        self.assertIn('sudo pacman -U "$@" </dev/tty || stop "pacman did not install the downloaded programs."', text)
        self.assertIn("exit 1", next(ln for ln in text.splitlines() if ln.startswith("stop() {")))
        self.assertLess(text.index('|| stop "pacman did not install the packages."'), text.rindex('setup "$@"'))     # the setup comes after, or not at all
        self.assertNotIn("$c </dev/tty", text)                                     # no command run from a glued string any more

    def test_the_login_screen_entries_are_part_of_the_installation(self):
        text = (ROOT / "install.sh").read_text()
        self.assertIn('set -- --preset "$preset" --no-packages', text)            # the packages are the script's, the entries the setup's
        self.assertIn('[ -n "$root_ok" ] && set -- "$@" --system', text)
        cpp = (ROOT / "tools/helper/install.cpp").read_text()
        self.assertIn("rootCommands({}, noPackages ? std::vector<std::string>{} : r.missing, r.comps, padWake)", cpp)
        self.assertIn("/usr/share/wayland-sessions/", cpp)

    def test_building_the_helper_shows_its_progress(self):
        self.assertIn('ZORIA_BUILD_PROGRESS=1 sh "$here/scripts/build-helper.sh" --if-stale', (ROOT / "install.sh").read_text())
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, ZORIA_BUILD_PROGRESS="1", ZORIA_HELPER_OBJ=str(Path(tmp) / "obj"), CXX="true")     # "true" compiles nothing, at once
            r = subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), str(Path(tmp) / "out")], env=env, capture_output=True, text=True, timeout=120)
            lines = [ln for ln in r.stderr.splitlines() if ln.startswith("  [")]
            self.assertGreater(len(lines), 10)
            self.assertRegex(lines[0], r"^  \[ 1/\d+\] ")
            self.assertEqual(lines[-1], "  [link ] zoria-helper")
            quiet = subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), str(Path(tmp) / "out2")],
                                   env={k: v for k, v in env.items() if k != "ZORIA_BUILD_PROGRESS"}, capture_output=True, text=True, timeout=120)
            self.assertNotIn("  [", quiet.stderr)                                # the session start's own build stays silent

    # ---- the welcome and the parts (the user, 2026-12-16: "pozwalal wybierac komponenty", a welcome that invites trying)
    def test_the_welcome_says_what_can_be_undone(self):
        out = self.run_(self.QUIET)
        welcome = out[out.index("Welcome"):out.index("1. Compositors")]
        for said in ("Settings → Presets", "Ctrl+Z", "backed up", "--uninstall", "zoria stat"):
            self.assertIn(said, welcome)

    def test_parts_are_switched_by_number_and_reach_the_setup(self):
        parts = [ln.split("\t")[0] for ln in subprocess.run([str(ROOT / "bin/zoria-helper"), "install", "--parts"], capture_output=True, text=True).stdout.splitlines()]
        self.assertEqual(parts[:2], ["cursors", "icons"])
        for shell in ("fish", "rc"):
            self.assertIn(shell, parts)
        out = self.run_(self.QUIET[:12] + ["p", f"{parts.index('fish') + 1} 2", "", "n"])
        plan = self.plan(out)
        self.assertRegex(plan, r"parts\s+left out: icons, fish")
        self.assertNotIn("icon themes", plan)                                     # left out, so not promised
        self.assertNotIn("  fish ", plan)
        self.assertNotIn("left out", self.plan(self.run_(self.QUIET)))            # Enter keeps every part as marked
        text = (ROOT / "install.sh").read_text()
        self.assertIn('[ -n "$without" ] && set -- "$@" --without "$without"', text)
        self.assertIn('[ -n "$with" ] && set -- "$@" --with "$with"', text)

    # ---- full, minimal or part by part (ROADMAP 10)
    APPS = ["fs", "fish", "rc", "menu", "weles", "index", "lacquer", "locket", "trawl", "nox", "siphon", "strata", "scrim", "sysadmin", "wpenguins", "raven", "cart"]

    def test_minimal_leaves_every_program_out_and_asks_for_none_of_their_packages(self):
        plan = self.plan(self.run_(self.QUIET[:12] + ["m", "n"], parts_need=False))
        self.assertRegex(plan, r"parts\s+left out: " + ", ".join(self.APPS) + "\n")
        self.assertIn("nothing to add", plan)
        self.assertIn("icon themes", plan)                                       # the themes stay: they are the shell's

    def test_full_asks_for_what_its_programs_need(self):
        for answers in (self.QUIET, self.QUIET[:12] + ["f", "n"]):
            plan = self.plan(self.run_(answers, parts_need=False))
            self.assertNotIn("left out", plan)
            self.assertEqual(self.packages(self.run_(answers, parts_need=False)), ["fuse3", "fish", "mpv", "qt6-webengine", "bubblewrap", "layer-shell-qt", "libvterm"])

    def test_the_last_choice_is_where_the_next_run_starts(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "zoria").mkdir()
            (Path(tmp) / "zoria/parts-out").write_text("trawl\nnox\n")
            out = self.run_(self.QUIET, config=tmp)                                # Enter: as kept, part by part
            self.assertIn("Enter = p", out)
            self.assertRegex(self.plan(out), r"parts\s+left out: trawl, nox\n")
            names = [ln.split("\t")[0] for ln in subprocess.run([str(ROOT / "bin/zoria-helper"), "install", "--parts"], capture_output=True, text=True,
                                                                env=dict(os.environ, ZORIA_BASE_CONFIG_HOME=tmp)).stdout.splitlines()]
            out = self.run_(self.QUIET[:12] + ["p", f"{names.index('trawl') + 1}", "", "n"], config=tmp)   # TRAWL ticked again
            self.assertRegex(self.plan(out), r"parts\s+left out: nox · added: trawl")
            self.assertNotIn("left out", self.plan(self.run_([], args=("--plan", "--yes"), config=tmp)))  # --yes: full

    # ---- Quickshell pinned (ROADMAP 10): the default since 2026-12-19, the download named in the plan
    def test_the_pinned_quickshell_is_the_default_and_named_in_the_plan(self):
        plan = self.plan(self.run_(self.QUIET, args=("--plan", "--system-quickshell")))
        self.assertRegex(plan, r"quickshell\s+the system's package \(--system-quickshell\)")
        self.PIN_PACKAGES, saved = "", self.PIN_PACKAGES                    # what building needs, missing here
        try:
            out = self.run_(self.QUIET, installed="quickshell hyprland")
        finally:
            self.PIN_PACKAGES = saved
        plan = self.plan(out)
        self.assertRegex(plan, r"quickshell\s+ZORIA's pinned build: download Quickshell 0\.3\.2 \(4f508be500de\) from https://github.com/quickshell-mirror/quickshell")
        for p in ("cmake", "ninja", "qt6-shadertools", "spirv-tools", "wayland-protocols", "cli11"):
            self.assertIn(p, self.packages(out))
        text = (ROOT / "install.sh").read_text()
        self.assertLess(text.index('sh "$here/scripts/build-quickshell.sh" --fetch'), text.index('setup "$@"'))   # before the setup takes over

    def test_the_setup_refuses_a_part_it_does_not_know(self):
        r = subprocess.run([str(ROOT / "bin/zoria-helper"), "install", "--without", "nothing-like-it"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)
        self.assertIn("--parts lists them", r.stderr)

    # ---- how the session starts (ROADMAP Open work 7.7: CART as the default interface, for a Steam Deck or a Steam Machine)
    def interface(self, out):
        return next(ln for ln in self.plan(out).splitlines() if ln.lstrip().startswith("interface")).split(None, 1)[1]

    def test_the_interface_is_asked_and_the_plan_names_it(self):
        out = self.run_(self.QUIET)
        page = out[out.index("3. How the session starts"):out.index("4. Optional software")]
        self.assertIn("the desktop", page)
        self.assertIn("CART first", page)
        self.assertIn("1 or 2, Enter = the desktop:", page)
        self.assertNotIn("Steam Deck or a Steam Machine: CART is suggested", page)
        self.assertTrue(self.interface(out).startswith("the desktop"))               # Enter: the desktop
        cart = self.run_(self.QUIET[:2] + ["7", "2"] + self.QUIET[3:])
        self.assertIn("not in the list: 7 (there are 2)", cart)                     # asked again
        self.assertTrue(self.interface(cart).startswith("CART first"))
        self.assertIn("leaving it reaches the desktop", self.interface(cart))
        self.assertTrue(self.interface(self.run_(self.QUIET[:2] + ["1"] + self.QUIET[3:])).startswith("the desktop"))

    def test_a_steam_deck_is_offered_cart_but_no_one_to_ask_is_the_desktop(self):
        for dmi in ("Valve Jupiter 1", "Valve Galileo 1"):                            # a Steam Deck (LCD, OLED)
            out = self.run_(self.QUIET, dmi=dmi)
            self.assertIn("1 or 2, Enter = CART first:", out)
            self.assertIn("This looks like a Steam Deck or a Steam Machine: CART is suggested.", out)
            self.assertTrue(self.interface(out).startswith("CART first"))
            self.assertTrue(self.interface(self.run_(self.QUIET[:2] + ["1"] + self.QUIET[3:], dmi=dmi)).startswith("the desktop"))
        yes = self.run_([], dmi="Valve Jupiter 1", args=("--plan", "--yes"))
        self.assertIn("(no questions: the desktop)", yes)
        self.assertTrue(self.interface(yes).startswith("the desktop"))               # --yes stays the desktop, even here

    def test_the_interface_given_on_the_command_line_is_not_asked(self):
        out = self.run_(self.QUIET[:2] + self.QUIET[3:], args=("--plan", "--interface", "cart"))
        self.assertIn("given on the command line: cart", out)
        self.assertNotIn("1 or 2, Enter", out)
        self.assertTrue(self.interface(out).startswith("CART first"))
        with tempfile.TemporaryDirectory() as tmp:
            r = subprocess.run(["sh", str(ROOT / "install.sh"), "--plan", "--interface", "tv"], capture_output=True, text=True, timeout=60,
                               stdin=subprocess.DEVNULL, env=dict(os.environ, ZORIA_INSTALL_ANSWERS=os.devnull, XDG_CACHE_HOME=tmp))
            self.assertEqual(r.returncode, 2)
            self.assertIn("--interface is desktop or cart", r.stderr)

    def test_the_interface_reaches_the_setup(self):
        text = (ROOT / "install.sh").read_text()
        self.assertIn('set -- --preset "$preset" --no-packages --interface "$interface"', text)
        self.assertIn('[ -z "$interface" ] || pass="$pass--interface$nl$interface$nl"', text)        # the setup alone, with no one to ask
        self.assertIn('steps="Compositors|Look|Interface|Software|Features|Parts|More|Plan"', text)
        cpp = (ROOT / "tools/helper/install.cpp").read_text()
        self.assertIn('values.set("config.cartAtStart", cart);', cpp)
        deps = subprocess.run([str(ROOT / "bin/zoria-helper"), "install", "--deps-tsv"], capture_output=True, text=True).stdout
        self.assertRegex(deps, r"(?m)^recommended\tInter\tinter-font\t")                  # CART's type is among the dependencies
        self.assertNotIn("python", deps)                    # CART's helpers are zoria-cart (C++, ROADMAP 199): no Python module asked for

    # ---- waking from the pad (ROADMAP 187): a root udev rule, for CART first or when asked for with --pad-wake
    def pad_wake(self, out):
        return next((ln.split(None, 2)[2] for ln in self.plan(out).splitlines() if ln.lstrip().startswith("pad wake")), None)

    def test_cart_first_brings_the_pad_wake_rule_and_the_plan_names_it(self):
        self.assertIsNone(self.pad_wake(self.run_(self.QUIET)))                                 # the desktop: no rule
        cart = self.pad_wake(self.run_(self.QUIET[:2] + ["2"] + self.QUIET[3:]))
        self.assertIn("/etc/udev/rules.d/70-zoria-pad-wake.rules", cart)
        self.assertIn("gamepads only", cart)
        self.assertIn("needs root", cart)
        self.assertIsNotNone(self.pad_wake(self.run_(self.QUIET, args=("--plan", "--pad-wake"))))     # asked for on the desktop
        yes = self.run_([], dmi="Valve Jupiter 1", args=("--plan", "--yes"))
        self.assertIsNone(self.pad_wake(yes))                                                     # --yes: the desktop, no rule
        self.assertIsNotNone(self.pad_wake(self.run_([], args=("--plan", "--yes", "--interface", "cart"))))

    def test_the_rule_is_one_of_the_setups_root_steps(self):
        text = (ROOT / "install.sh").read_text()
        self.assertIn('--pad-wake) pad_wake=1; pass="$pass$a$nl" ;;', text)                # reaches the setup with the rest
        self.assertIn('[ "$interface" = cart ] && pad_wake=1', text)
        self.assertIn("the gamepad wake rule)? [y/N]", text)                                    # behind the one sudo question
        self.assertFalse([ln for ln in text.splitlines() if "udev" in ln and ln.lstrip().startswith("sudo ")])   # the setup runs it
        cpp = (ROOT / "tools/helper/install.cpp").read_text()
        self.assertIn('if (iface == "cart") padWake = true;', cpp)
        self.assertIn('{"sudo", "install", "-Dm644", padWakeSource(), PAD_WAKE_RULE}', cpp)
        self.assertTrue((ROOT / "integrations/udev/70-zoria-pad-wake.rules").is_file())

    # ---- the rest
    def test_the_authors_programs_come_from_githubs_own_answer(self):
        out = self.run_(self.QUIET[:-1] + ["y", "a"])
        self.assertRegex(out, r"1\s+hoard\s+v9\.9\.9")
        for gone in ("someone-elses", "old-thing", "no-package"):                  # a fork, an archive, nothing pacman installs
            self.assertNotIn(gone, out)
        self.assertNotIn("evil.example", out)                                      # only GitHub's own release addresses
        plan = self.plan(out)
        self.assertNotIn("tally", plan)
        self.assertIn("https://github.com/Re-V0/hoard/releases/download/v9.9.9/hoard-9.9.9-1-x86_64.pkg.tar.zst", plan)
        self.assertRegex(plan, r"sudo pacman -U \S+/zoria/install/hoard-9\.9\.9-1-x86_64\.pkg\.tar\.zst")
        self.assertNotIn(".sig", plan)
        self.assertIn("not verified by a signature", plan)                         # said, not hidden

    def test_a_look_for_one_kind_of_machine_is_offered_only_there(self):
        self.assertNotIn("ATTACHE", self.run_(self.QUIET))
        there = self.run_(self.QUIET, dmi="ThinkPad T42")
        for name in ("ATTACHE", "BENTO (of ATTACHE)", "MEMO (of ATTACHE)"):
            self.assertIn(name, there)

    def test_no_one_to_ask_is_the_setup_alone_as_before(self):
        text = (ROOT / "install.sh").read_text()
        self.assertIn('if [ ! -t 0 ] && [ -z "$yes" ] && [ -z "$plan_only" ] && [ -z "$parts_mode" ] && [ -z "${ZORIA_INSTALL_ANSWERS:-}" ]; then', text)
        r = subprocess.run(["sh", str(ROOT / "install.sh"), "--check"], capture_output=True, text=True, timeout=120, stdin=subprocess.DEVNULL)
        self.assertNotIn("1. Compositors", r.stdout)

    def test_root_commands_wait_for_a_yes(self):
        text = (ROOT / "install.sh").read_text()
        self.assertLess(text.index('ask "Run what needs root with sudo (packages, the login-screen entries)? [y/N]"'), text.rindex('sudo pacman -S --needed "$@" </dev/tty'))
        self.assertLess(text.index('ask "Install the packages with sudo? [y/N]"'), text.index('sudo pacman -S --needed "$@" </dev/tty'))   # --parts: its own
        self.assertIn("(no one to ask: nothing is run with sudo; the commands are printed)", text)
        runs = [ln for ln in text.splitlines() if ln.lstrip().startswith("sudo ")]
        self.assertEqual(len(runs), 3)                                             # the two transactions, each behind that question; --parts' own
        self.assertTrue(all("|| stop " in ln for ln in runs))


if __name__ == "__main__":
    unittest.main()
