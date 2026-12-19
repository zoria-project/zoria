import QtQuick
import QtTest
import "../../modules/desktop/hare.js" as Pet
import "../../modules/desktop"
import "../../services/settingsFile.js" as SettingsFile

TestCase {
    id: test
    name: "Desktop"
    when: windowShown
    width: 128; height: 128
    visible: true

    HareSprite { id: hare; pixel: 4 }
    function test_care() {
        const hour = 3600000
        let s = Pet.advance(null, 0)
        s = Pet.care(s, hour, "play")
        compare(s.energy, 74)
        compare(s.bond, 1)
        s = Pet.care(s, hour, "sleep")
        verify(s.sleeping)
        compare(Pet.care(s, hour, "play").bond, 1)
        s = Pet.advance(JSON.parse(JSON.stringify(s)), 2 * hour)
        verify(!s.sleeping && s.energy > 99)
        s = Pet.advance(s, 100 * hour)
        compare(s.food, 0)
        compare(Pet.mood(s), "Hungry")
        compare(Pet.care(s, s.time, "feed").food, 25)
        compare(Pet.care(s, s.time, "wash").clean, 100)
    }
    function test_hare() {
        verify(hare.waiting)
        hare.play("hop")
        tryVerify(() => hare.frame > 0)
        hare.visible = false
        verify(!hare.animating && !hare.waiting)
        compare(hare.pose, "rest")
        hare.visible = true
        hare.play("play")
        tryCompare(hare, "pose", "rest", 2500)
        hare.still = true
        verify(!hare.waiting)
        hare.play("play")
        verify(!hare.animating)
        tryCompare(hare, "pose", "rest", 2000)
        hare.still = false
    }
    function test_hare_actions() {
        for (const action of ["feed","wash","play","sniff"]) {
            hare.play(action)
            compare(hare.pose, action)
            tryVerify(() => hare.frame > 0)
        }
        hare.sleeping = true
        compare(hare.pose, "settle")
        hare.play("feed")
        compare(hare.pose, "settle")
        tryVerify(() => hare.recline >= 4)
        const progress = hare.recline
        hare.sleeping = false
        compare(hare.recline, progress)
        hare.sleeping = true
        compare(hare.recline, progress)
        tryCompare(hare, "pose", "rest", 1600)
        compare(hare.recline, 10)
        verify(!hare.waiting)
        tryCompare(hare, "inhale", true, 2000)
        hare.sleeping = false
        compare(hare.pose, "wake")
        tryCompare(hare, "pose", "rest", 1600)
        compare(hare.recline, 0)
        verify(hare.waiting)
        hare.still = true
        hare.sleeping = true
        compare(hare.recline, 10)
        verify(!hare.animating && !hare.inhale)
        hare.sleeping = false
        compare(hare.recline, 0)
        hare.still = false
    }
    function test_settings() {
        const old = { "config.iconStyle": "cde", "config.fastfetchProfile": "cde", "config.desktopHare": true,
                      "config.dockPins": ["a", "b"], "theme.font": "My Font" }
        const decoded = SettingsFile.decode(JSON.stringify(old))
        compare(decoded.error, "")
        compare(decoded.values["config.iconStyle"], "theme")
        compare(decoded.values["config.fastfetchProfile"], "maximalist")
        compare(decoded.values["theme.font"], "My Font")
        compare(decoded.values["config.dockPins"], ["a", "b"])
        const saved = SettingsFile.encode(decoded.values)
        compare(JSON.parse(saved)._version, 3)
        compare(SettingsFile.decode(saved), decoded)
        verify(SettingsFile.decode('{"_version":999}').error.length > 0)
        verify(SettingsFile.decode('[').error.length > 0)
        verify(SettingsFile.decode('null').error.length > 0)
        compare(SettingsFile.decode(saved).values["config.desktopHare"], true)
        // 2: the shell's programs under its earlier names are zoria-* (ROADMAP 189: INDEX's pin), SHELLAC was revish-music;
        // a name that only looks like one stays, and a file already at 2 is not touched
        const pins = SettingsFile.decode(JSON.stringify({ _version: 1, "config.dockPins": ["Alacritty", "revish-files", "zaiac-weles.desktop", "revish-music"],
                                                          "config.fileManager": "revish-files", "config.dockPinsPerWorkspace": { "1": ["zaiac-files"] },
                                                          "config.note": "revish-filesystem" })).values
        compare(pins["config.dockPins"], ["Alacritty", "zoria-files", "zoria-weles.desktop", "lacquer"])
        compare(pins["config.fileManager"], "zoria-files")
        compare(pins["config.dockPinsPerWorkspace"]["1"], ["zoria-files"])
        compare(pins["config.note"], "revish-filesystem")
        compare(SettingsFile.decode(JSON.stringify({ _version: 2, "config.fileManager": "revish-files" })).values["config.fileManager"], "revish-files")
        // 3: SHELLAC is LACQUER; a file already at 3 is not touched
        const music = SettingsFile.decode(JSON.stringify({ _version: 2, "config.dockPins": ["shellac.desktop", "shellacking"],
                                                           "config.dockPinsPerWorkspace": { "2": ["shellac"] } })).values
        compare(music["config.dockPins"], ["lacquer.desktop", "shellacking"])
        compare(music["config.dockPinsPerWorkspace"]["2"], ["lacquer"])
        compare(SettingsFile.decode(JSON.stringify({ _version: 3, "config.dockPins": ["shellac"] })).values["config.dockPins"], ["shellac"])
    }
    function test_fonts() {
        compare(SettingsFile.face("Cormorant SC", ["Noto Serif Display"]), "Noto Serif Display")
        compare(SettingsFile.face("Cormorant SC", ["Cormorant SC"]), "Cormorant SC")
        compare(SettingsFile.face("Cormorant Garamond", []), "serif")
        compare(SettingsFile.face("BlexMono Nerd Font", []), "monospace")
        compare(SettingsFile.face("User font", []), "User font")
    }
}
