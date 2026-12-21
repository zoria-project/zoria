"""STRATA, the day journal (PRESETS D42; services/Journal.qml, modules/panels/StrataPanel.qml): what it keeps is what the
user chose — the application in front (its name, never a window's title) and what played; the calendar's events and the
notes saved are read as the day is shown; idle time is not counted. Your own words are one markdown file a day in
~/Documents/Journal. The user's pick "A, the logbook": the hours top to bottom, the entry, the month."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
read = lambda p: (ROOT / p).read_text()


class Keeping(unittest.TestCase):
    def test_names_never_titles(self):
        j = read("services/Journal.qml")
        app = j.split("function activeApp() {")[1].split("\n    }")[0]
        self.assertIn("id.appId", app)
        self.assertNotIn("title", app)
        self.assertNotRegex(j, r"\.title\b")                                      # no window title anywhere in what it keeps

    def test_only_what_the_user_chose(self):
        j = read("services/Journal.qml")
        sample = j.split("function sample() {")[1].split("\n    }")[0]
        self.assertIn("Config.journalApps && !idleMon.isIdle", sample)
        self.assertIn('return own(app) ? "" : app', j)                              # the shell itself is not counted
        self.assertIn('app === "org.quickshell"', j)              # idle time is not counted
        self.assertIn("if (Config.journalMusic) {", sample)
        self.assertIn("for (const m of Media.musicNow)", sample)                   # every music player, not only the one shown
        for not_kept in ("Screenshot", "Alerts", "Notifs", "Clipboard"):            # the user left these out
            self.assertNotIn(not_kept, j)
        self.assertIn("timeout: 300", j)

    def test_music_is_any_music_player_and_never_a_browser_or_a_video_player(self):
        import re
        m = read("services/Media.qml")
        pattern = re.compile(m.split("readonly property var notMusic: /")[1].split("/\n")[0])
        for music in ("spotify Spotify org.mpris.MediaPlayer2.spotify", "lacquer LACQUER org.mpris.MediaPlayer2.lacquer",
                      "org.gnome.Rhythmbox3 Rhythmbox org.mpris.MediaPlayer2.rhythmbox", "audacious", "strawberry", "elisa", "mpd"):
            self.assertIsNone(pattern.search(music.lower()), music)
        for other in ("firefox Firefox org.mpris.MediaPlayer2.firefox.instance_1_124", "chromium", "google-chrome", "brave-browser",
                      "mpv mpv org.mpris.MediaPlayer2.mpv", "vlc VLC media player", "io.github.celluloid_player.Celluloid", "haruna",
                      "plasma-browser-integration", "dragnet"):
            self.assertIsNotNone(pattern.search(other.lower()), other)
        self.assertIn("if (!p.isPlaying || !isMusic(p)) continue", m)

    def test_a_browser_is_no_media_player_unless_asked(self):
        import re
        m = read("services/Media.qml")
        pattern = re.compile(m.split("readonly property var browsers: /")[1].split("/\n")[0])
        for b in ("firefox Firefox org.mpris.MediaPlayer2.firefox.instance_1_124", "chromium", "google-chrome", "brave-browser", "plasma-browser-integration", "dragnet"):
            self.assertIsNotNone(pattern.search(b.lower()), b)
        for player in ("spotify Spotify org.mpris.MediaPlayer2.spotify", "lacquer LACQUER org.mpris.MediaPlayer2.lacquer", "mpv mpv org.mpris.MediaPlayer2.mpv",
                       "vlc VLC media player", "org.gnome.Rhythmbox3 Rhythmbox", "elisa", "haruna"):
            self.assertIsNone(pattern.search(player.lower()), player)              # video players stay: they are players
        self.assertIn("(Mpris.players.values || []).filter(p => Config.mediaBrowsers || !isBrowser(p))", m)
        self.assertIn("property bool mediaBrowsers: false", read("config/Config.qml"))

    def test_where_it_is_kept(self):
        j = read("services/Journal.qml")
        self.assertIn('"/zoria/strata"', j)                                        # the record: the state folder
        self.assertIn('Quickshell.env("ZORIA_JOURNAL_DIR") || (home + "/" + Config.journalDir)', j)
        self.assertIn('root.entryDir + "/" + day + ".md"', j)                     # your words: one markdown file a day
        self.assertIn("if (pendingDate !== \"\" && pendingDate !== viewDate) flushEntry()", j)   # never into another day

    def test_spans(self):
        j = read("services/Journal.qml")
        touch = j.split("function touch(list, key, value, s) {")[1].split("\n    }")[0]
        self.assertIn("last.e >= s - gap", touch)                                   # a span goes on across short silence
        self.assertIn("Object.assign({}, last, { e: s })", touch)


class Panel(unittest.TestCase):
    def test_the_logbook(self):
        panel = read("modules/panels/StrataPanel.qml")
        for part in ("StrataDay {", "StrataWeek {", "StrataMonth {", "Journal.setEntry(text)", 'Journal.step(Journal.strataMode === "week" ? -7 : -1)', "solid: true"):
            self.assertIn(part, panel)
        day = read("components/StrataDay.qml")
        for lane in ("Journal.view.apps", "Journal.events", "Journal.view.music", "Journal.view.notes"):
            self.assertIn(lane, day)

    def test_wiring(self):
        shell = read("shell.qml")
        self.assertIn('PanelLoader { wanted: Panels.isOpen("strata") && !Panels.hosted("strata"); StrataPanel {} }', shell)
        self.assertIn('LazyLoader { active: app === "strata"; StrataPanel {} }', read("app.qml"))       # its own process (hosted)
        self.assertIn("if (!Config.journal || !recordLoaded || !recorder) return", read("services/Journal.qml"))   # only the shell records
        self.assertIn('target: "strata"', shell)
        self.assertIn('key: "strata"', read("services/Panels.qml"))
        settings, config = read("services/Settings.qml"), read("config/Config.qml")
        for key in ("journal", "journalApps", "journalMusic", "journalDir"):
            self.assertRegex(settings, rf'group: "STRATA", target: "config", key: "{key}".*noPreset: true')
            self.assertRegex(config, rf"property (bool|string) {key}:")
        self.assertIn('property string journalDir: "Documents/Journal"', config)
        self.assertIn('"STRATA"', read("modules/settings/settingsPages.js"))


if __name__ == "__main__":
    unittest.main()
