"""What the shell costs when nobody is looking (2026-12-03): closed panels are not built, nothing polls by starting a
process every second or two where an event or a file says the same, and the discrete GPU is never woken to be asked how
busy it is. Measured before the change in a headless session with STANDARD: 355 MB PSS and a 20 s start with every panel
built at start; 207 MB and 8 s with the panels built when first opened."""
import os
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text()


class LazyPanels(unittest.TestCase):
    PANELS = ["MediaPanel", "TimerPanel", "NotesPanel", "GrinderPanel", "NetPanel", "DownloadsPanel", "SchedPanel",
              "CommandsPanel", "SettingsPanel", "WindowPanel", "AdminPanel", "CheatSheet", "TaskList", "Welcome"]

    def test_closed_panels_are_not_built(self):
        shell = read("shell.qml")
        for name in self.PANELS:
            self.assertNotRegex(shell, rf"(?m)^\s{{4}}{name} \{{\}}", name + " is built at every start")
            self.assertRegex(shell, rf"PanelLoader \{{ wanted: [^;]+;( sticky: true;)? {name} \{{\}} \}}", name)
        self.assertIn("sticky: true; AdminPanel", shell)                    # its terminal may be running something
        self.assertIn("readonly property bool firstStart", (ROOT / "services/Ui.qml").read_text())   # noticed without the window

    def test_only_the_control_build_in_use_exists(self):
        shell = read("shell.qml")
        self.assertIn("LazyLoader { active: !Config.dotLeaders && !Config.prefsPanes; Sidebar {} }", shell)
        self.assertIn("LazyLoader { active: Config.dotLeaders; ControlForm {} }", shell)
        self.assertIn("LazyLoader { active: Config.prefsPanes; ControlPrefs {} }", shell)

    def test_the_loader_lets_go_after_a_while(self):
        loader = read("components/PanelLoader.qml")
        self.assertIn("active: wanted || kept", loader)
        self.assertIn("else if (!sticky) release.restart()", loader)
        self.assertIn("property Timer release: Timer", loader)            # a child would be what it builds

    def test_settings_panel_takes_the_requested_page_when_built(self):
        # built on demand, it must not depend on having heard the domainRequested signal
        self.assertIn("property string group: aero && Settings.requestedDomain", read("modules/panels/SettingsPanel.qml"))

    def test_wallpaper_is_decoded_at_screen_size(self):
        self.assertIn("sourceSize.width: width; sourceSize.height: height", read("shell.qml"))


class Polling(unittest.TestCase):
    def test_sysmon_reads_slowly_when_nothing_shows_it(self):
        sysmon = read("services/SysMon.qml")
        self.assertIn("import qs.config", sysmon)
        self.assertIn("readonly property int interval: live ? 2000 : 15000", sysmon)
        self.assertIn('root.gpuWanted ? "gpu" : ""', sysmon)

    def test_sysmon_never_wakes_the_discrete_gpu(self):
        script = read("scripts/sysmon.sh")
        self.assertIn('[ "${1:-}" = gpu ] && command -v nvidia-smi >/dev/null 2>&1 && nvidia_awake', script)
        out = subprocess.run(["sh", str(ROOT / "scripts/sysmon.sh")], capture_output=True, text=True, timeout=20)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertNotIn("GPU ", out.stdout)                                  # not asked: not read
        for key in ("MemTotal", "DISK", "NET", "TEMP", "LOAD", "UP"):
            self.assertIn(key, out.stdout)

    def test_workspaces_follow_events(self):
        kwin = read("services/KWin.qml")
        self.assertIn("function onFocusedWorkspaceChanged()", kwin)
        self.assertIn('"state-watch"', kwin)
        self.assertIn("interval: Compositor.nativeSession && !root.evented ? 1000 : 10000", kwin)
        self.assertIn('if (cmd == "state-watch")', read("tools/helper/wf.cpp"))

    def test_keyboard_layout_follows_events_on_hyprland(self):
        kbd = read("services/Kbd.qml")
        self.assertIn('event.name === "activelayout"', kbd)
        self.assertNotRegex(kbd, r"interval: 2000; running: Compositor.nativeSession; repeat: true")

    def test_network_follows_networkmanager(self):
        net = read("services/Net.qml")
        self.assertIn('command: ["nmcli", "monitor"]', net)
        self.assertIn("interval: monitor.running ? 60000 : 10000", net)

    def test_brightness_without_a_backlight_is_not_asked_every_few_seconds(self):
        self.assertIn("root.brightnessAvailable ? 3000 : 60000", read("services/Display.qml"))

    def test_no_new_process_every_second(self):
        """A repeating timer of a second or less must not start a process (they are for clocks and animation)."""
        offenders = []
        for path in list((ROOT / "services").glob("*.qml")) + list((ROOT / "modules").rglob("*.qml")):
            text = path.read_text()
            for m in re.finditer(r"Timer \{[^{}]*?interval: (\d+)[^{}]*?repeat: true[^{}]*?onTriggered: ([^\n]*)", text):
                legacy_kwin = "!Compositor.nativeSession" in m.group(0)     # the old KWin session (D7, D18): not a target
                if int(m.group(1)) <= 1000 and not legacy_kwin and re.search(r"\.running = true|refresh\(\)", m.group(2)):
                    offenders.append(f"{path.relative_to(ROOT)}: {m.group(0)[:90]}")
        self.assertEqual(offenders, [])


class ReservedNames(unittest.TestCase):
    def test_no_property_takes_a_reserved_name(self):
        """`property bool console` in a singleton stopped the whole shell from loading ("Illegal property name"): every
        QML file that imports it fails in a chain. JavaScript's globals cannot be property names."""
        import re
        bad = []
        names = ("console", "eval", "arguments", "Math", "JSON", "Qt", "Date", "Number", "String", "Object", "Array")
        for path in list(ROOT.glob("*.qml")) + list((ROOT / "services").rglob("*.qml")) + list((ROOT / "modules").rglob("*.qml")) + \
                list((ROOT / "components").rglob("*.qml")) + list((ROOT / "config").rglob("*.qml")):
            for m in re.finditer(r"^\s*(?:readonly\s+|required\s+|default\s+)*property\s+\S+\s+(\w+)", path.read_text(), re.M):
                if m.group(1) in names:
                    bad.append(f"{path.relative_to(ROOT)}: {m.group(1)}")
        self.assertEqual(bad, [])


class WayfireStateWatch(unittest.TestCase):
    def test_state_watch_prints_only_changes(self):
        # the shared loop: print now, then only when the produced text differs
        src = read("tools/helper/wf.cpp")
        self.assertIn("static void watchChanges(const std::function<std::string()>& produce)", src)
        self.assertIn('if (cur != last)', src)


if __name__ == "__main__":
    unittest.main()
