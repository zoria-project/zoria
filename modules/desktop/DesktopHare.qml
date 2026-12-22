// ROADMAP 62, 209. The rabbit out on the desktop: one small input region, behind normal windows. A click opens its burrow
// (Burrow.qml), and it goes in; hiding it stops everything here.
import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Io
import "burrow.js" as Life
import qs.config
import qs.services

PanelWindow {
    id: window
    property real now: Date.now()
    property var pet: Life.advance(null, now)
    property bool ready: false
    function save(next) { pet = next; checkpoint.setText(JSON.stringify(next)) }
    function care(action) {
        if (!ready) return
        if (action === "back") { greet(); return }
        now = Date.now()
        const thing = Life.gift(pet), before = pet.bond
        save(Life.act(pet, now, action))
        if (pet.bond === before) return
        const does = action === "give" ? "feed" : "play"
        if (burrow.item) { burrow.item.gave = thing; burrow.item.react(does) }
        else hare.play(does)
    }
    HareDay {
        id: today
        function keep(next) { if (window.ready && JSON.stringify(next) !== JSON.stringify(window.pet)) window.save(next) }
        onLeft: thing => { if (window.ready) keep(Life.put(Life.advance(window.pet, Date.now()), thing)) }
        onNoticed: if (window.ready) keep(Life.noticed(Life.advance(window.pet, Date.now())))
        onGone: window.expanded = false
        onBack: window.greet()
    }
    // you are here again after an hour or more: it comes out of the ground and stands up
    function greet() {
        if (!ready || expanded) return
        now = Date.now()
        save(Life.act(pet, now, "wake"))
        Qt.callLater(() => { if (hare.visible) hare.play("greet") })
    }
    readonly property var worn: Life.dressed(Config.hareHead, Config.hareBody, Config.hareDresses, now, asleep, music)
    function look() {                                  // a new day digs a room; a tune played today is found in it
        now = Date.now()
        let next = Life.advance(pet, now)
        if (music) next = Life.put(next, "note")
        if (JSON.stringify(next) !== JSON.stringify(pet)) save(next)
    }
    function toggle() { expanded = !expanded; if (expanded) look() }
    function state(): string {
        return JSON.stringify({ open: expanded, name: Config.hareName, day: Life.days(pet, now), phase: Life.phase(pet, now), says: Life.says(pet, now),
            wish: pet.wish, bond: pet.bond, rooms: pet.rooms, naming: burrow.item ? burrow.item.naming : false, asleep: asleep, nest: pet.nest, notices: pet.notices,
            worn: worn, pose: hare.pose, away: today.away, room: burrow.item ? burrow.item.where : -1, carrying: burrow.item ? burrow.item.carried : "",
            // where it stands, and the burrow's lower edge: from the screen's left and bottom
            at: [(leftSide ? margins.left : (screen ? screen.width : 0) - margins.right - width) + width / 2, margins.bottom + hare.pixel * 14], under: floor })
    }
    FileView {
        id: checkpoint
        path: Quickshell.statePath("hare.json")
        printErrors: false
        blockWrites: true
        onLoaded: {
            let saved = null
            try { saved = JSON.parse(text()) } catch (e) { console.warn("Invalid hare save", e) }
            window.start(saved)
        }
        onLoadFailed: window.start(null)
    }
    function start(saved) {
        if (ready) return
        now = Date.now()
        ready = true
        save(Life.advance(saved, now))
        look()
    }
    Timer { interval: 60000; running: window.ready; repeat: true; onTriggered: window.look() }

    readonly property bool leftSide: Config.hareSide === "left"
    readonly property int inset: 14 + (Config.desktopIconSide === Config.hareSide
        && (Config.desktopIconsOn || Config.desktopShortcuts.length || Config.desktopFiles.length) ? Config.desktopIconSize + 56 : 0)
    readonly property int floor: (Config.barPosition === "bottom" ? Config.barHeight + Config.barInset : 0)
        + (Config.dockStyle !== "none" && Config.dockVisibility === "always" ? Config.dockIconSize + 44 : 0)
    // Move the small layer surface itself, and keep the input mask over the rabbit.
    property int distance: 0
    property int direction: 1
    property int steps: 0
    property int danceStep: 0
    readonly property int limit: Math.max(0, (screen ? screen.width : 0) - implicitWidth - inset
        - 14 - (Config.desktopIconSide !== Config.hareSide ? Config.desktopIconSize + 56 : 0))
    readonly property bool music: Media.musicNow.length > 0
    readonly property bool asleep: Life.phase(pet, now) === "asleep"
    readonly property bool freeToMove: ready && visible && !today.away && hare.pose !== "greet" && !expanded && !hit.containsMouse && !hit.pressed && !Config.reducedMotion && !asleep
    function stopWalking() {
        steps = 0
        if (hare && (hare.pose === "walk" || hare.pose === "dance")) hare.rest()
    }
    onFreeToMoveChanged: if (!freeToMove) stopWalking()
    onLeftSideChanged: { stopWalking(); distance = 0; direction = 1 }
    onLimitChanged: distance = Math.min(distance, limit)
    onMusicChanged: {
        stopWalking()
        danceStep = 0
        if (ready) look()
        if (music && freeToMove && hare.waiting) hare.play("dance")
    }
    Timer {
        running: window.freeToMove && hare.waiting
        interval: window.steps ? 140 : window.music ? 1250 : 2800 + Math.floor(Math.random() * 2400)
        onTriggered: {
            if (window.music && ++window.danceStep % 4 !== 0) { hare.play(window.danceStep % 3 === 0 ? "play" : "dance"); return }
            if (!window.steps) {
                if (!window.music && Math.random() < 0.5) {
                    hare.play(Life.phase(window.pet, window.now) === "digging" ? "dig" : Math.random() < 0.5 ? "sniff" : "blink")
                    return
                }
                window.steps = 2 + Math.floor(Math.random() * 4)
                if (Math.random() < 0.3) window.direction *= -1
            }
            if (window.distance <= 0) window.direction = 1
            else if (window.distance >= window.limit) window.direction = -1
            window.steps--
            hare.play(window.limit > 0 ? "walk" : "hop")
        }
    }
    anchors { bottom: true; left: window.leftSide; right: !window.leftSide }
    margins { left: window.inset + window.distance; right: window.inset + window.distance; bottom: 14 + window.floor }
    property bool expanded: false
    implicitWidth: hare.implicitWidth
    implicitHeight: hare.implicitHeight
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    mask: Region { item: window.expanded ? null : hit }
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "zoria-desktop"
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None

    LazyLoader {
        id: burrow
        active: window.expanded
        Burrow {
            screen: window.screen
            pet: window.pet
            now: window.now
            leftSide: window.leftSide
            bottomGap: window.floor
            onActed: action => window.care(action)
            worn: window.worn
            onDelivered: errand => window.save(Life.carry(window.pet, errand))
            onNamed: name => Settings.setConfig("hareName", name)
            onMoveRequested: Settings.setConfig("hareSide", window.leftSide ? "right" : "left")
            onHideRequested: Settings.setConfig("desktopHare", false)
            onDismissed: window.expanded = false
        }
    }
    HareSprite {
        id: hare
        visible: !window.expanded && !today.away       // it is down there now
        head: window.worn.head
        body: window.worn.body
        pixel: Math.max(2, Math.min(6, Config.hareSize))
        facingLeft: window.leftSide ? window.direction < 0 : window.direction > 0
        onFrameChanged: {
            if (pose !== "walk" || !window.freeToMove || frame < 2 || frame > 6) return
            window.distance = Math.max(0, Math.min(window.limit, window.distance + window.direction * [1, 3, 4, 3, 1][frame - 2] * pixel))
        }
        still: Config.reducedMotion
        sleeping: window.asleep
    }
    MouseArea {
        id: hit
        anchors.fill: hare
        anchors.topMargin: (hare.sleeping ? 26 : 6) * hare.pixel
        anchors.leftMargin: 3 * hare.pixel
        anchors.rightMargin: 3 * hare.pixel
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        hoverEnabled: true
        Accessible.role: Accessible.Button
        Accessible.name: "Open " + (Config.hareName.trim() || "the rabbit") + "'s burrow"
        Accessible.onPressAction: window.toggle()
        onContainsMouseChanged: Ui.middleHover(hit, containsMouse, () => window.care("give"))
        onClicked: ev => {
            if (ev.button === Qt.MiddleButton) window.care("give")
            else window.toggle()
        }
    }
}
