"""Rules for the shell's QML that nothing else would catch until the shell runs."""
import re
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKIP = {".work", "generated_images", ".git", "packaging"}     # packaging: a built package's copy of the tree


def qml_files():
    for p in ROOT.rglob("*.qml"):
        if not SKIP & set(p.relative_to(ROOT).parts):
            yield p


def ipc_blocks(text):
    """The body of each IpcHandler { ... }, by counting braces."""
    for m in re.finditer(r"\bIpcHandler\s*\{", text):
        depth, i = 1, m.end()
        while depth and i < len(text):
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        yield text[m.end():i]


def blanked(text):
    """The same length, with comments and the insides of strings and regular expressions blanked out."""
    def blank(m):
        t = m[0]
        if t[0] == "/" and t[1] not in "/*":                             # a quote inside /[`"]/ opens no string
            return "/" + " " * (len(t) - 2) + "/"
        return t[0] + " " * (len(t) - 2) + t[-1] if t[0] in "\"'`" else re.sub(r"[^\n]", " ", t)
    return re.sub(r"//[^\n]*|/\*.*?\*/|(?:(?<=[(,=:|&!?\[;{])|(?<=[(,=:|&!?\[;{] )|(?<=return ))/(?:[^/\\\n\[]|\\.|\[(?:[^\]\\\n]|\\.)*\])+/|\"(?:[^\"\\\n]|\\.)*\"|'(?:[^'\\\n]|\\.)*'|`(?:[^`\\]|\\.)*`", blank, text, flags=re.S)


class Blanked(unittest.TestCase):
    def test_a_quote_in_a_regular_expression_opens_no_string(self):
        for t, kept in (('if (/[\\s\\/;`"]/.test(a)) b = `x`; c', "b = "), ("a = b / c; d = `e` / f", "d = "), ("x: a.replace(/'/g, 1) + 'y'; z", "; z"), ("// it's\nq", "q")):
            self.assertEqual(len(blanked(t)), len(t))
            self.assertIn(kept, blanked(t))
        self.assertEqual(blanked("a = b / c; d = e / f"), "a = b / c; d = e / f")


def elements(blank, names):
    """(where it starts, where its inside starts, its inside with the elements in it blanked) of each `Name { ... }`."""
    for m in re.finditer(r"(?<![\w.])(?:" + names + r")\s*\{", blank):
        depth, i, own = 1, m.end(), []
        while depth and i < len(blank):
            depth -= blank[i] == "}"
            own.append(blank[i] if depth == 1 or blank[i] == "\n" else " ")
            depth += blank[i] == "{"
            i += 1
        yield m.start(), m.end(), "".join(own)


def said(own, name):
    """What is bound to a property of an element, over as many lines as it takes; None when it is not there."""
    m = re.search(r"(?<![\w.])" + name + r"\s*:", own)
    if not m:
        return None
    depth, i = 0, m.end()
    while i < len(own):
        c = own[i]
        depth += (c in "([") - (c in ")]")
        if depth == 0 and c == ";":
            break
        if depth == 0 and c == "\n" and own[m.end():i].strip() and not re.search(r"[?:+&|=(,-]\s*$", own[m.end():i]) and not re.match(r"\s*[?:+&|.]", own[i:]):
            break
        i += 1
    return own[m.end():i].strip()


def ours(said):
    """Whether nothing but the shell's own words and signs can come out of it: strings written there and Theme's glyphs,
    whatever the choice between them hangs on."""
    said = said.strip()
    while said.startswith("(") and said.endswith(")"):
        said = said[1:-1].strip()
    depth, cuts = 0, {"?": [], ":": [], "+": []}
    for i, c in enumerate(said):
        depth += (c in "([") - (c in ")]")
        if depth == 0 and c in cuts:
            cuts[c].append(i)
    if cuts["?"]:
        first, open_ = cuts["?"][0], 0
        for i in sorted(cuts["?"] + cuts[":"]):
            open_ += 1 if said[i] == "?" else -1
            if open_ == 0:
                return ours(said[first + 1:i]) and ours(said[i + 1:])
        return False
    if cuts["+"]:
        at = [-1] + cuts["+"] + [len(said)]
        return all(ours(said[a + 1:b]) for a, b in zip(at, at[1:]))
    return bool(re.fullmatch(r"([\"'`])\s*\1|[\d.]+|Theme\.g\w*(\([^()]*\))?", said))


class Singletons(unittest.TestCase):
    def test_no_curly_brace_above_the_pragma(self):
        # Quickshell stops looking for "pragma Singleton" at the first "{", even inside a comment; the file is then a plain
        # type, and every Foo.bar() elsewhere fails at run time ("Property 'bar' of object Foo is not a function").
        # services/Journal.qml was caught this way (2026-12-05).
        bad = []
        for p in qml_files():
            lines = p.read_text(errors="replace").splitlines()
            n = next((i for i, l in enumerate(lines) if re.match(r"\s*pragma\s+Singleton\b", l)), None)
            if n is not None and any("{" in l for l in lines[:n]):
                bad.append(str(p.relative_to(ROOT)))
        self.assertEqual(bad, [])


class StrangersWords(unittest.TestCase):
    # A Text that is not told its format guesses, and takes <img src="http://..."> in the title of a page, a song, a
    # message for a picture to fetch: whoever wrote it hears from the shell (2026-12-22, found by tests/launcher_trawl.py).
    MARKUP = {"components/TypeText.qml", "modules/bar/ListRow.qml", "modules/notifications/NotificationCard.qml"}     # each escapes what is not its own

    def test_a_text_is_plain_unless_every_word_is_ours(self):
        bad = []
        for p in qml_files():
            text = p.read_text(errors="replace")
            for at, _, own in elements(blanked(text), "Text|Label|Controls\\.Label"):
                words = said(own, "text")
                # with no text of its own it is a type, or is written to from elsewhere: nobody here knows with what
                if said(own, "textFormat") is None and (words is None or not ours(words)):
                    bad.append(f"{p.relative_to(ROOT)}:{text.count(chr(10), 0, at) + 1}: {(words or 'no text')[:60]}")
        self.assertEqual(bad, [], "add textFormat: Text.PlainText")
        self.assertRegex((ROOT / "components/Txt.qml").read_text(), r"textFormat: Text\.PlainText")

    def test_markup_only_where_it_is_escaped(self):
        found = {str(p.relative_to(ROOT)) for p in qml_files() if re.search(r"\b(StyledText|RichText|MarkdownText|AutoText)\b", blanked(p.read_text(errors="replace")))}
        self.assertEqual(found, self.MARKUP)
        for f in self.MARKUP:
            self.assertRegex((ROOT / f).read_text(), r'"&lt;"', f)

    def test_tooltips_have_no_format_to_set(self):
        bad = [f"{p.relative_to(ROOT)}: {m[1][:80]}" for p in qml_files() for m in re.finditer(r"ToolTip\.text:\s*(.+)", p.read_text(errors="replace"))
               if not ours(blanked(m[1])) and 'replace(/</g' not in m[1]]
        self.assertEqual(bad, [], 'x.replace(/</g, "‹")')

    def test_the_rule_itself(self):
        for words in ('"a + b"', 'root.open ? " " : " "', "Theme.g( )", 'Theme.gPlay + " "', '(a.b === " " ? " " : c ? Theme.g(1) : " ")', "Theme.g(root.on ? 1 : 2)"):
            self.assertTrue(ours(blanked(words)), words)
        for words in ("modelData.name", '" " + root.title', 'a ? " " : b.name', "Theme.g(1) + x", "Media.title", "f(x)", ""):
            self.assertFalse(ours(blanked(words)), words)
        sample = 'Text { text: a.b }\nText {\n    Item { textFormat: 1 }\n    text: x ? "{"\n        : y.z   // "\n    color: "red"\n}'
        self.assertEqual([said(own, "text") for _, _, own in elements(blanked(sample), "Text")], ["a.b", 'x ? " "\n        : y.z'])


class Ipc(unittest.TestCase):
    def test_functions_the_command_line_can_call(self):
        # "qs ipc call <target> show ..." is read as "qs ipc show", and a parameter named "date" (a QML type) keeps the
        # function from being registered at all; both were caught by tests/strata_panel.py (2026-12-05).
        bad = []
        for p in qml_files():
            text = p.read_text(errors="replace")
            for block in ipc_blocks(text):
                for name, params in re.findall(r"function\s+(\w+)\s*\(([^)]*)\)", block):
                    if name in ("show", "call", "prop"):
                        bad.append(f"{p.relative_to(ROOT)}: {name}()")
                    if re.search(r"\bdate\s*:", params):
                        bad.append(f"{p.relative_to(ROOT)}: {name}(date: ...)")
        self.assertEqual(bad, [])


class StartsWithTheShell(unittest.TestCase):
    def test_no_interface_sound_hooks(self):
        for folder in ("services", "config", "modules", "components"):
            for path in (ROOT / folder).rglob("*.qml"):
                self.assertNotRegex(path.read_text(), r"\b(?:Sounds\.|TypingSounds\b|SoundEffect\s*\{)", str(path))
        self.assertNotIn('target: "sounds"', (ROOT / "shell.qml").read_text())
        self.assertTrue((ROOT / "modules/settings/SoundSettings.qml").exists())

    def test_services_that_keep_things_run_from_the_start(self):
        # a singleton is made on first use; these must keep things from the start, not from the first look at their panel
        # (the clipboard history missed copies, STRATA missed the day; caught by tests/locket_panel.py, 2026-12-05)
        shell = (ROOT / "shell.qml").read_text()
        for name in ("NetMon", "Clipboard", "Journal"):
            self.assertRegex(shell, rf"readonly property var \w+: {name}\b")


class UsersListP1(unittest.TestCase):
    """ROADMAP 23: small things that were broken, each kept fixed."""

    def test_a_fraction_slider_is_not_rounded_to_its_ends(self):
        s = (ROOT / "modules/settings/SettingSlider.qml").read_text()
        self.assertIn("decimal || percent || s < 1 ? Number(n.toFixed(4)) : Math.round(n)", s)     # volume was 0 or 100 only

    def test_arrow_keys_pass_over_the_search_rows_of_the_column_browser(self):
        b = (ROOT / "modules/launcher/ColumnBrowser.qml").read_text()
        self.assertIn("roots[i].prefix && !byKey", b)
        self.assertEqual(b.count(", true); return true }"), 2)                                      # Up and Down
        self.assertIn("if (n === 0 && roots[i] && roots[i].prefix) { enter(i); return }", b)       # Enter goes in

    def test_settings_in_the_desktop_menu_is_not_the_admin_panel(self):
        m = (ROOT / "services/Menus.qml").read_text()
        self.assertNotRegex(m, r'Settings…", action: "ui:admin"')
        self.assertIn('{ key: "admin", label: "System Administration…" }', m)
        self.assertIn('if (key === "admin") rows = [{ label, action: "ui:admin" }]', m)
        self.assertIn('if (key === "settings") rows = [{ label, run: () => Settings.openDomain("PRESETS") }]', m)

    def test_overview_grid_and_show_desktop_have_keys(self):
        import json
        keys = dict((k, a) for k, a in json.loads((ROOT / "assets/keys.json").read_text())["keys"])
        self.assertEqual([keys["Meta+W"], keys["Meta+G"], keys["Meta+D"]], [["qs", "ui:overview"], ["qs", "ui:grid"], ["qs", "ui:desktop"]])
        w = (ROOT / "tools/helper/adapters/wayfire.cpp").read_text()
        self.assertIn('{"ui:overview", "scale"}, {"ui:grid", "expo"}', w)       # theirs to toggle: a command could not close them


class ShellLockRules(unittest.TestCase):
    """The shell's own lock (services/ShellLock.qml, PRESETS D44); tests/lock_session.py runs it in a private session."""
    def lock_ipc(self):
        text = (ROOT / "shell.qml").read_text()
        return next(b for b in ipc_blocks(text) if 'target: "lock"' in b)

    def test_only_the_password_unlocks(self):
        body = self.lock_ipc()
        self.assertNotRegex(body, r"function\s+(unlock|release|open|cancel)\b")
        self.assertNotIn("kept.locked = false", body)
        lock = (ROOT / "services/ShellLock.qml").read_text()
        # kept.locked goes false in three places only: after a success, and when the compositor never confirmed
        self.assertEqual(lock.count("kept.locked = false"), 2)
        self.assertIn("onTriggered: if (kept.locked && !root.secure)", lock)

    def test_nothing_typed_reaches_the_state_or_a_log(self):
        lock = (ROOT / "services/ShellLock.qml").read_text()
        state = lock[lock.index("function state()"):]
        state = state[:state.index("\n    }")]
        for word in ("entry", "pending", "typed"):
            self.assertNotIn(word, state)
        self.assertNotRegex(lock, r"console\.(log|warn|error|info)")
        self.assertNotRegex((ROOT / "components/GhostScan.qml").read_text(), r"console\.|text:\s*ShellLock\.entry\b")

    def test_the_shadows_rings_are_made_by_hand_and_only_when_seen(self):
        """A Repeater made fourteen hidden rings in every box, and Qt 6.12 fell in its list of them (a crash on 2026-12-22)."""
        code = re.sub(r"//.*", "", (ROOT / "components/ShadowRings.qml").read_text())
        self.assertNotIn("Repeater", code)
        self.assertIn("if (!made || !visible) return", code)

    def test_no_inline_part_has_the_name_of_a_file(self):
        """An inline `component Scan:` beside services/Scan.qml loaded in a fresh shell and failed in a running one (release 15)."""
        files = {p.stem: p for d in ("modules", "components", "services", "config") for p in (ROOT / d).rglob("*.qml")}
        for path in [*files.values(), ROOT / "shell.qml", ROOT / "app.qml"]:
            for name in re.findall(r"(?m)^\s*component ([A-Z]\w*):", path.read_text()):
                self.assertNotIn(name, files, f"{path.relative_to(ROOT)}: component {name}")

    def test_the_scan_is_drawn_at_the_screens_own_size_and_its_picture_is_only_shown(self):
        # letters drawn small and enlarged three times came out in steps (2026-12-22); IdentScan opens a file dialog when clicked
        scan = (ROOT / "components/GhostScan.qml").read_text()
        self.assertNotRegex(scan, r"(?m)^\s*(scale|transform):")
        self.assertNotRegex(scan, r"\b(IdentScan|MouseArea|TapHandler)\s*\{")

    def test_tests_never_reach_pam_and_real_sessions_never_take_the_test_password(self):
        lock = (ROOT / "services/ShellLock.qml").read_text()
        self.assertIn('Quickshell.env("ZORIA_TEST") === "1" && (Quickshell.env("ZORIA_TEST_LOCK_PASSWORD")', lock)
        submit = lock[lock.index("function submit()"):lock.index("function succeeded()")]
        self.assertLess(submit.index("if (testAuth)"), submit.index("pam.start()"))
        for script in ("scripts/session.sh", "scripts/labwc-session.sh"):      # a real session never runs with ZORIA_TEST
            self.assertIn('[ -z "${ZORIA_TEST:-}" ] ||', (ROOT / script).read_text())
        stub = (ROOT / "tests/bin/hyprlock").read_text()
        self.assertNotIn("exec", stub)
        self.assertIn("exit 1", stub)

    def test_no_test_opens_a_program_of_this_machine(self):
        """xdg-open in a test is a stand-in: in the private sessions, in those with applications of their own, and in run.py's stages"""
        import tempfile
        sys.path.insert(0, str(ROOT / "tests"))
        import privatewl
        import shots
        self.assertEqual((ROOT / "tests/bin/xdg-open").resolve(), ROOT / "tests/nowhere/xdg-open")
        with tempfile.TemporaryDirectory() as d:
            for path in (str(privatewl.TEST_BIN), shots.fixed_apps(d)["PATH"], str(ROOT / "tests/nowhere") + ":/usr/bin"):
                self.assertEqual(Path(shutil.which("xdg-open", path=path)).resolve(), ROOT / "tests/nowhere/xdg-open")
            self.assertEqual(shutil.which("hyprlock", path=shots.fixed_apps(d)["PATH"]), str(ROOT / "tests/bin/hyprlock"))
            log = Path(d) / "opened"
            subprocess.run([ROOT / "tests/nowhere/xdg-open", "https://example.org/a b"], env={"ZORIA_TEST_OPENED": str(log), "PATH": "/usr/bin"}, check=True)
            self.assertEqual(log.read_text(), "https://example.org/a b\n")
        self.assertIn("HERE / 'nowhere'", (ROOT / "tests/run.py").read_text())

    def test_no_test_changes_this_machine(self):
        """A click that misses in a test must not turn the computer off, lock it, dim it or show the name of its network."""
        import tempfile
        real = lambda name: shutil.which(name, path="/usr/bin") is not None
        with tempfile.TemporaryDirectory() as d:
            env = {"PATH": f"{ROOT / 'tests/bin'}:/usr/bin", "ZORIA_WORK": d}
            run = lambda *a: subprocess.run(a, env=env, capture_output=True, text=True)
            for name in ("systemctl", "loginctl", "brightnessctl", "powerprofilesctl", "pkexec", "nmcli"):
                for folder in ("tests/bin", "tests/nowhere"):
                    self.assertEqual((ROOT / folder / name).resolve(), ROOT / "tests/nowhere/machine")
            # nothing here may reach the real programs even if the stand-in is wrong: a verb they do not know
            for call in (["systemctl", "--user", "no-such-verb"], ["loginctl", "no-such-verb"], ["brightnessctl", "-q", "no-such-verb"],
                         ["powerprofilesctl", "no-such-verb"]):
                self.assertEqual(run(*call).returncode, 0, call)
            self.assertEqual(run("pkexec", "true").returncode, 126)
            self.assertEqual(run("nmcli", "radio", "wifi", "off").stdout, "")
            noted = (Path(d) / "machine.calls").read_text().splitlines()
            self.assertEqual(noted, ["systemctl --user no-such-verb", "loginctl no-such-verb", "brightnessctl -q no-such-verb",
                                     "powerprofilesctl no-such-verb", "pkexec true", "nmcli radio wifi off"])
            self.assertIn("wifi:connected:Lantern:", run("nmcli", "-t", "-f", "TYPE,STATE,CONNECTION,DEVICE", "device").stdout)
            if real("systemctl"):
                self.assertIn("systemd", run("systemctl", "--version").stdout)
        text = (ROOT / "tests/nowhere/machine").read_text()
        asks = text[text.index("case $name:$verb in"):text.index("esac", text.index("case $name:$verb in"))]
        for verb in ("poweroff", "reboot", "suspend", "hibernate", "halt", "lock-session", "terminate", "set", "start", "stop"):
            self.assertNotRegex(asks, rf"[a-z]:{verb}\b")

    def test_every_reload_waits_for_the_unlock(self):
        for p in qml_files():
            if p.name == "ShellLock.qml":
                continue
            self.assertNotIn("Quickshell.reload(", p.read_text(), p.relative_to(ROOT))

    def test_the_lock_script_asks_the_shell_first(self):
        text = (ROOT / "scripts/labwc-lock.sh").read_text()
        self.assertLess(text.index("ipc call lock now"), text.index("exec hyprlock"))
        self.assertIn('"secure":true', text)
        self.assertIn('"gaveUp":true', text)
        self.assertLess(text.index("pgrep -u"), text.index("ipc call lock now"))   # never a second hyprlock


class Stage1Regressions(unittest.TestCase):
    """Regressions fixed from real-world daily use and fresh ThinkPad installs."""

    def test_every_icon_path_uses_safe_fallback(self):
        # Calling Quickshell.iconPath(name) without `true` or with a string fallback that is also absent returns
        # Qt's magenta-black checkerboard instead of "" (so AppIcon never falls back).
        bad = []
        for p in qml_files():
            text = p.read_text(errors="replace")
            for m in re.finditer(r"Quickshell\.iconPath\(", text):
                depth, i = 1, m.end()
                while depth and i < len(text):
                    depth += {"(": 1, ")": -1}.get(text[i], 0)
                    i += 1
                args = text[m.end():i - 1]
                if not re.search(r",\s*true\s*$", args):
                    bad.append(f"{p.relative_to(ROOT)}: Quickshell.iconPath({args})")
        self.assertEqual(bad, [])

    def test_media_popup_anchors_to_active_ticker(self):
        bar = (ROOT / "modules/bar/Bar.qml").read_text()
        self.assertIn("id: rightTicker", bar)
        self.assertIn('Config.mediaPosition === "center" ? centerTicker', bar)
        self.assertIn('Config.mediaPosition === "right" ? rightTicker', bar)

    def test_wayfire_activation_never_hunts_workspaces(self):
        win = (ROOT / "services/Windows.qml").read_text()
        self.assertIn("if (Compositor.wayfire && wayfire) wayfire.focus(w)", win)
        self.assertIn("else if (Compositor.labwc) huntWorkspace(w)", win)

    def test_dock_and_windows_stay_stable_across_title_changes(self):
        win = (ROOT / "services/Windows.qml").read_text()
        self.assertIn("function syncWindows()", win)
        self.assertIn("function syncDockWindows()", win)
        wf = (ROOT / "services/WayfireWindows.qml").read_text()
        self.assertIn("property var frontApps", wf)
        for path in ("modules/dock/Dock.qml", "modules/bar/TaskStrip.qml"):
            self.assertIn("ListModel { id: keysModel }", (ROOT / path).read_text())

    def test_right_click_dismisses_notifications_and_alerts(self):
        card = (ROOT / "modules/notifications/NotificationCard.qml").read_text()
        self.assertIn("onTapped: Notifs.dismiss(root.notif)", card)
        grp = (ROOT / "modules/notifications/NotificationGroup.qml").read_text()
        self.assertEqual(grp.count("onTapped: Notifs.dismissGroup(root.groupKey)"), 2)
        alert = (ROOT / "modules/notifications/AlertCard.qml").read_text()
        # waiting: acknowledged; already acknowledged (shown only in the opened list): the list closes
        self.assertIn("onTapped: { if (root.done) Alerts.panelOpen = false; else Alerts.acknowledge(root.alert.key) }", alert)
        self.assertIn('label: "HIDE"', alert)
        notifs = (ROOT / "services/Notifs.qml").read_text()
        self.assertIn("try { n.dismiss() }", notifs)              # once: tests/notif_mute.py closes one and reads the log
        self.assertNotIn("n.tracked = false", notifs)

    def test_pkgbuild_ships_app_qml(self):
        pkg = (ROOT / "packaging/arch/PKGBUILD").read_text()
        self.assertIn("cp -a shell.qml app.qml ", pkg)


class Stage2ScalingAndFrames(unittest.TestCase):
    """Bigger window buttons across presets and compositors, plus global shell UI scaling."""

    def test_global_ui_scale_is_registered_as_no_preset_and_wired_through_base_props(self):
        cfg = (ROOT / "config/Config.qml").read_text()
        theme = (ROOT / "config/Theme.qml").read_text()
        settings = (ROOT / "services/Settings.qml").read_text()
        displays = (ROOT / "modules/settings/DisplaySettings.qml").read_text()
        self.assertIn("property int uiScale: 100", cfg)
        self.assertIn("readonly property int barHeight:", cfg)
        self.assertIn("readonly property int dockIconSize:", cfg)
        self.assertIn("readonly property int fontNormal:", theme)
        self.assertIn('key: "uiScale", type: "int", min: 75, max: 200, step: 5', settings)
        self.assertIn("noPreset: true", next(ln for ln in settings.splitlines() if 'key: "uiScale"' in ln))
        self.assertIn("readonly property var scaledBaseProp:", settings)
        self.assertIn('Settings.setConfig("uiScale", v)', displays)
        self.assertIn("stepSize: 5", displays)

    def test_window_frame_buttons_are_ergonomically_sized_across_families(self):
        import json
        frames = json.loads((ROOT / "assets/frames.json").read_text())
        deco = frames["deco"]
        for k in ("porcelain", "lichen", "raku"):
            self.assertGreaterEqual(deco[k]["button_size"], 16, k)
        for k in ("nextstep", "oxide", "brass", "attache", "bento", "memo", "aero", "starglass", "lagoon", "blackout"):
            self.assertGreaterEqual(deco[k]["button_size"], 18, k)
        for k, v in frames["presets"].items():
            h = v.get("titlebar", {}).get("height", 28)
            if h > 0:
                self.assertGreaterEqual(h, 22, k)

    def test_window_frame_scale_is_wired_end_to_end(self):
        import json
        import os
        import subprocess
        import tempfile
        cfg = (ROOT / "config/Config.qml").read_text()
        settings = (ROOT / "services/Settings.qml").read_text()
        displays = (ROOT / "modules/settings/DisplaySettings.qml").read_text()
        floating = (ROOT / "modules/panels/FloatingPanel.qml").read_text()
        aero_tb = (ROOT / "components/AeroTitleBar.qml").read_text()
        self.assertIn("property int frameScale: 100", cfg)
        self.assertIn("readonly property real frameScaleFactor:", cfg)
        self.assertIn('key: "frameScale", type: "int", min: 75, max: 200, step: 5', settings)
        self.assertIn("noPreset: true", next(ln for ln in settings.splitlines() if 'key: "frameScale"' in ln))
        self.assertIn('Settings.setConfig("frameScale", v)', displays)
        self.assertIn("Config.frameScaleFactor", floating)
        self.assertIn("Config.frameScaleFactor", aero_tb)
        with tempfile.TemporaryDirectory() as tmp:
            cfg_dir = Path(tmp) / "zoria"
            cfg_dir.mkdir(parents=True)
            (cfg_dir / "preset").write_text("porcelain\n")
            env = {**os.environ, "XDG_CONFIG_HOME": tmp, "ZORIA_BASE_CONFIG_HOME": tmp, "ZORIA_COMPOSITOR": "wayfire"}
            r = subprocess.run([str(ROOT / "bin/zoria-helper"), "apply", "option", "frameScale", "150"], env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            wf = (cfg_dir / "wayfire.ini").read_text()
            deco = (cfg_dir / "deco.conf").read_text()
            # PORCELAIN base titlebar height 34 * 1.5 = 51; font 10 * 1.5 = 15; button_size 18 * 1.5 = 27
            self.assertIn("title_height = 51", wf)
            self.assertIn("font = Inter 15", wf)
            self.assertIn("button_size = 27", deco)

    def test_media_popup_clears_taskbar_and_media_resets_clock_on_replay(self):
        popup = (ROOT / "modules/bar/MediaPopup.qml").read_text()
        # the gap to the bar is measured to the bar as drawn and shared by every bar popup (the user, 2026-12-10)
        placement = (ROOT / "components/PopupPlacement.qml").read_text()
        self.assertIn("readonly property int breath:", placement)
        self.assertIn("function clearanceOf(item)", placement)
        for name in ("MediaPopup", "BarPopup"):
            text = (ROOT / f"modules/bar/{name}.qml").read_text()
            self.assertIn("gap: placement.breath + root.barClearance", text, name)
            self.assertIn("anchor.margins.top: placement.upwards ? -placement.anchorMargin : 0", text, name)
            self.assertIn("anchor.margins.bottom: placement.upwards ? 0 : -placement.anchorMargin", text, name)
        self.assertIn("placement.clearanceOf(anchorItem)", (ROOT / "modules/bar/JumpList.qml").read_text())
        media = (ROOT / "services/Media.qml").read_text()
        self.assertIn("function resetClock()", media)
        self.assertIn("function onPostSeeked()", media)
        self.assertIn("function onPositionChanged()", media)
        self.assertIn("p >= len + 0.4", media)


class MixAndMatch(unittest.TestCase):
    """What the walk through the mixes outside the presets found (ROADMAP 81, tests/mix_sweep.py)."""

    def test_no_dock_where_the_dock_style_says_so(self):
        shell = (ROOT / "shell.qml").read_text()
        self.assertIn('Config.dockStyle === "none" || Config.dockStyle === "taskstrip"', shell)
        self.assertIn('|| Config.barStyle === "deskpanel" ? [] : Quickshell.screens', shell)       # nor over the desk panel, which has its own launchers
        self.assertIn('Config.dockStyle !== "none" && Config.dockStyle !== "taskstrip"', (ROOT / "components/PopupPlacement.qml").read_text())

    def test_the_panel_edge_says_it_has_no_effect_under_the_desk_panel(self):
        settings = (ROOT / "services/Settings.qml").read_text()
        self.assertIn('requires: ["unless:barStyle=deskpanel"]', settings)
        self.assertIn('if (kind === "unless")', settings)


class Stage3Attache(unittest.TestCase):
    """Richer retro workstation style for ATTACHE (the group windows went with PROGMAN's style code, 2026-12-10)."""

    def test_attache_has_status_leds_deep_bevels_and_sculpted_keycaps(self):
        import json
        for name in ("attache", "bento", "memo"):
            v = json.loads((ROOT / f"presets/{name}.json").read_text())["values"]
            self.assertEqual(v["config.bevelDepth"], 2, name)
            self.assertIs(v["config.statusLeds"], True, name)
            self.assertIn("cpu", v["config.barModules"], name)
        self.assertIn("id: ledBezel", (ROOT / "modules/bar/Bar.qml").read_text())
        self.assertIn("readonly property bool keycap:", (ROOT / "modules/bar/BarButton.qml").read_text())


class Stage4FileManagerAndIcons(unittest.TestCase):
    """Native Qt 6 file manager (zoria-files; its name is still to be chosen), Dolphin & Nemo theming, Trash opening, and icon inheritance/fallbacks."""

    def test_dolphin_and_nemo_session_profile_theming(self):
        import os
        import subprocess
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            cfg_dir = Path(tmp) / "zoria"
            cfg_dir.mkdir(parents=True)
            (cfg_dir / "preset").write_text("looking-glass\n")
            (cfg_dir / "icon-theme").write_text("Papirus-Dark\n")
            env = {**os.environ, "XDG_CONFIG_HOME": tmp, "ZORIA_BASE_CONFIG_HOME": tmp, "ZORIA_COMPOSITOR": "wayfire"}
            r = subprocess.run([str(ROOT / "bin/zoria-helper"), "apply", "theme", "WONDERLAND"], env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            prof = cfg_dir / "profiles/native"
            kdeg = (prof / "kdeglobals").read_text()
            self.assertIn("[Colors:Header]", kdeg)
            self.assertIn("[Colors:Selection]", kdeg)
            self.assertIn("Theme = Papirus-Dark", kdeg.replace("Theme=Papirus-Dark", "Theme = Papirus-Dark"))
            self.assertFalse((Path(tmp) / "kdeglobals").exists())
            gtk3 = (prof / "gtk-3.0/gtk.css").read_text()
            self.assertIn(".nemo-places-sidebar", gtk3)
            self.assertIn(".path-bar button", gtk3)
            gini = (prof / "gtk-3.0/settings.ini").read_text()
            self.assertIn("1", gini)

    def test_icon_resolver_handles_absolute_paths_inherited_themes_and_missing_fallbacks(self):
        import json
        import os
        import subprocess
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            icons_root = Path(tmp) / "icons"
            (icons_root / "ChildTheme/scalable/apps").mkdir(parents=True)
            (icons_root / "ParentTheme/48x48/apps").mkdir(parents=True)
            (icons_root / "ChildTheme/index.theme").write_text("[Icon Theme]\nName=Child\nInherits=ParentTheme\n")
            (icons_root / "ParentTheme/index.theme").write_text("[Icon Theme]\nName=Parent\n")
            child_svg = icons_root / "ChildTheme/scalable/apps/child-app.svg"
            parent_svg = icons_root / "ParentTheme/48x48/apps/inherited-app.svg"
            abs_svg = Path(tmp) / "custom-abs.svg"
            bad_file = Path(tmp) / "corrupt.png"
            svg_body = '<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><rect width="16" height="16"/></svg>'
            child_svg.write_text(svg_body)
            parent_svg.write_text(svg_body)
            abs_svg.write_text(svg_body)
            bad_file.write_text("not an image")
            env = {**os.environ, "ZORIA_ICON_DIRS": str(icons_root)}
            r = subprocess.run(
                [str(ROOT / "bin/zoria-helper"), "icons", "lookup", "ChildTheme",
                 "child-app", "inherited-app", str(abs_svg), str(bad_file), "totally-nonexistent-icon-xyz"],
                env=env, capture_output=True, text=True, check=True)
            got = json.loads(r.stdout)
            self.assertEqual(got["child-app"], str(child_svg))
            self.assertEqual(got["inherited-app"], str(parent_svg))
            self.assertEqual(got[str(abs_svg)], str(abs_svg))
            self.assertEqual(got[str(bad_file)], "")
            self.assertEqual(got["totally-nonexistent-icon-xyz"], "")

    def test_native_qt6_file_manager_and_trash_routing(self):
        import json
        import os
        import subprocess
        import tempfile
        self.assertTrue((ROOT / "bin/zoria-files").is_file())
        with tempfile.TemporaryDirectory() as tmp:
            state = Path(tmp) / "state"
            (state / "zoria").mkdir(parents=True)
            (state / "zoria/app-theme.json").write_text(json.dumps({"preset": "TEA PARTY", "uiScale": 135, "dark": True}))
            sample = Path(tmp) / "folder"
            sample.mkdir()
            (sample / "hello.txt").write_text("hi")
            env = {**os.environ, "QT_QPA_PLATFORM": "offscreen", "XDG_STATE_HOME": str(state), "XDG_DATA_HOME": str(Path(tmp) / "data")}
            r = subprocess.run([str(ROOT / "bin/zoria-files"), "--dump-json", str(sample)], env=env, capture_output=True, text=True, check=True)
            line = [ln for ln in r.stdout.splitlines() if ln.startswith("{")][-1]
            info = json.loads(line)
            self.assertEqual(info["preset"], "TEA PARTY")
            self.assertEqual(info["uiScale"], 135)
            self.assertEqual(info["count"], 1)
            self.assertEqual(info["entries"][0]["name"], "hello.txt")
        dock = (ROOT / "modules/dock/Dock.qml").read_text()
        self.assertIn('Icons.openFolder("trash:///")', dock)
        self.assertNotIn('["xdg-open", "trash:///"]', dock)

    def test_three_new_rich_launchers_are_registered_and_wired(self):
        settings = (ROOT / "services/Settings.qml").read_text()
        for style in ("looking-glass", "descent", "deck"):                    # the two decks are one style now (launcherDeckTiles)
            self.assertIn(f'"{style}"', settings)
        launcher = (ROOT / "modules/launcher/Launcher.qml").read_text()
        self.assertIn("LookingGlassLauncher {", launcher)
        self.assertIn("CommandCenter {", launcher)
        lg = (ROOT / "modules/launcher/LookingGlassLauncher.qml").read_text()
        self.assertIn("function itemsForNode(node)", lg)
        self.assertIn("function handle(key)", lg)
        self.assertIn("function handleEscape()", lg)
        cc = (ROOT / "modules/launcher/CommandCenter.qml").read_text()
        self.assertIn("property bool atelier: false", cc)
        self.assertIn("function handle(key)", cc)
        ws = (ROOT / "modules/bar/Workspaces.qml").read_text()
        self.assertNotIn("readonly property string suit:", ws)
        self.assertTrue((ROOT / "modules/sidebar/LookingGlassControl.qml").is_file())
        sidebar = (ROOT / "modules/sidebar/Sidebar.qml").read_text()
        self.assertIn('source: "LookingGlassControl.qml"', sidebar)


class Imports(unittest.TestCase):
    def test_a_file_that_uses_the_settings_imports_them(self):
        # Config and Theme live in qs.config. A file that names them without importing it loads all the same, and every
        # binding that touches them fails with a ReferenceError: that is how the shell stopped seeing every media player
        # for an afternoon (services/Media.qml, 2026-12-09).
        import re
        missing = []
        files = list((ROOT / "services").glob("*.qml")) + list((ROOT / "modules").rglob("*.qml")) + list((ROOT / "components").glob("*.qml"))
        for p in files:
            text = p.read_text()
            code = re.sub(r"//[^\n]*", "", text)
            if re.search(r"\b(Config|Theme)\.", code) and "import qs.config" not in text:
                missing.append(str(p.relative_to(ROOT)))
        self.assertEqual(missing, [])

    def test_a_file_that_uses_a_service_imports_them(self):
        # The same for the singletons of qs.services: a bar chip called Ui without the import and threw on every hover
        # (modules/bar/Chip.qml, 2026-12-16), which no test that only opens things over IPC reaches.
        import re
        names = [p.stem for p in (ROOT / "services").glob("*.qml") if "pragma Singleton" in p.read_text()]
        pattern = re.compile(r"(?<![\w.])(" + "|".join(names) + r")\.[a-z]")
        missing = []
        for p in list((ROOT / "modules").rglob("*.qml")) + list((ROOT / "components").glob("*.qml")):
            text = p.read_text()
            code = re.sub(r"//[^\n]*", "", text)
            code = re.sub(r'"(?:[^"\\\n]|\\.)*"', '""', code)
            if pattern.search(code) and "import qs.services" not in text:
                missing.append(f"{p.relative_to(ROOT)}: {pattern.search(code).group(0)}")
        self.assertEqual(missing, [])



if __name__ == "__main__":
    unittest.main()
