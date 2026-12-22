// ROADMAP 62, 209. The rabbit out on the desktop: one small input region, behind normal windows. A click opens its burrow
// (Burrow.qml), and it goes in; hiding it stops everything here. It can be stroked, picked up and put down elsewhere (in
// your hand it is on a surface of its own, HareFlight.qml), and called by a double click on the bare desktop.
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
        if (action === "hide") { if (burrow.item) burrow.item.hide(); return }
        now = Date.now()
        const thing = Life.gift(pet), before = pet.bond
        const next = Life.act(pet, now, action)
        if (next !== pet) save(next)
        if (action === "stroke" && !burrow.item) { if (hare.pose === "stroke") hare.frame = Math.min(hare.frame, 6); else hare.play("stroke") }
        if (pet.bond === before || ["stroke", "fetch", "found"].indexOf(action) >= 0) return      // those show themselves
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
    readonly property var worn: Life.dressed(Config.hareHead, Config.hareBody, Config.hareDresses, now, asleep, music, Life.phase(pet, now) === "digging")
    // to where you double-clicked: straight there, up on its hind legs, and then about its own business
    function come(x) {
        if (!ready || expanded || roams || today.away || !screen || working) return
        if (asleep) { now = Date.now(); save(Life.act(pet, now, "wake")) }
        const there = Math.max(0, Math.min(limit, (leftSide ? x : screen.width - x) - width / 2 - inset))
        stopWalking()
        if (Config.reducedMotion) { distance = there; hare.play("call") } else { hare.rest(); bound = there }
    }
    Connections { target: Menus; function onCalled(x, scr) { if (!scr || !window.screen || scr.name === window.screen.name) window.come(x) } }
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
            worn: worn, pose: hare.pose, away: today.away, held: roams, home: pet.home, hiding: burrow.item ? burrow.item.hidden : -1, word: burrow.item ? burrow.item.word : "", ball: burrow.item ? burrow.item.ballAt() : [], room: burrow.item ? burrow.item.where : -1, carrying: burrow.item ? burrow.item.carried : "",
            // where it stands, and the burrow's lower edge: from the screen's left and bottom
            at: [(roams ? handX : homeX) + hare.width / 2, (roams ? (screen ? screen.height : 0) - handY - hare.height : margins.bottom + lift) + hare.pixel * 14], under: floor,
            chore: { kind: chore.kind, working: working, over: chore.over, label: chore.label, pct: chore.fish ? chore.fish.pct : -1, big: chore.big,
                at: [homeX + (leftSide ? 1 : -1) * chore.cells * hare.pixel / 2 + (leftSide ? hare.width : 0), margins.bottom + lift + 8 * hare.pixel] },
            flying: flight.item ? flight.item.there : false })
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
        settle()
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
    readonly property int limit: Math.max(0, (screen ? screen.width : 0) - hare.implicitWidth - inset
        - 14 - (Config.desktopIconSide !== Config.hareSide ? Config.desktopIconSize + 56 : 0))
    readonly property bool music: Media.musicNow.length > 0
    readonly property bool asleep: Life.phase(pet, now) === "asleep"
    property real bound: -1                            // where it was called to; -1: nowhere
    property bool strayed: false                       // it has walked: a wider screen does not put it back
    function settle() { if (!strayed && pet.home >= 0) distance = Math.round(pet.home * limit) }
    readonly property bool freeToMove: ready && visible && !today.away && !roams && !landing && hare.pose !== "greet" && !expanded && (bound >= 0 || !hit.containsMouse) && !hit.pressed && !working && !Config.reducedMotion && !asleep
    // At work (HareChore.qml): it stays in its place, turned to where there is room, and the window grows that way. To fish
    // it sits on a block of earth with the hole cut open. While you hold it the window keeps its size: the pointer counts from it.
    readonly property bool can: ready && !expanded && !today.away && !asleep && !landing
    readonly property int most: Math.max(0, limit - chore.cells * hare.pixel)      // no farther out than this, or the kettle has no room
    readonly property bool wanted: can && !roams && chore.kind !== ""
    readonly property bool working: wanted && distance <= most && bound < 0
    property bool grown: false
    property int lift: 0
    function place() {
        if (roams) return
        grown = working
        lift = working && chore.kind === "rod" ? 14 + 18 * hare.pixel : 0
    }
    function goToWork() {
        if (!wanted || distance <= most) return
        if (Config.reducedMotion) distance = most
        else { hare.rest(); bound = most }
    }
    onWantedChanged: goToWork()
    onMostChanged: goToWork()
    onWorkingChanged: { if (working) { stopWalking(); hare.rest() } place() }
    onRoamsChanged: if (!roams) place()
    Connections { target: chore; function onKindChanged() { window.place() } }
    function stopWalking() {
        steps = 0
        bound = -1
        if (hare && (hare.pose === "walk" || hare.pose === "dance")) hare.rest()
    }
    // a moment later: stopping changes where it is bound for and its pose, which freeToMove is made of (a binding loop, in the log)
    onFreeToMoveChanged: if (!freeToMove) Qt.callLater(halt)
    function halt() { if (!freeToMove) stopWalking() }
    onLeftSideChanged: { stopWalking(); distance = 0; direction = 1; if (ready) save(Object.assign({}, pet, { home: -1 })) }
    onLimitChanged: { distance = Math.min(distance, limit); settle() }
    onMusicChanged: {
        stopWalking()
        danceStep = 0
        if (ready) look()
        if (music && freeToMove && hare.waiting) hare.play("dance")
    }
    Timer {
        running: window.freeToMove && hare.waiting
        interval: window.bound >= 0 ? 40 : window.steps ? 140 : window.music ? 1250 : 2800 + Math.floor(Math.random() * 2400)
        onTriggered: {
            if (window.bound >= 0) {
                if (Math.abs(window.bound - window.distance) < 2) { window.bound = -1; hare.play("call"); return }
                window.direction = window.bound > window.distance ? 1 : -1
                window.strayed = true
                hare.play("walk")
                return
            }
            if (window.music && ++window.danceStep % 4 !== 0) { hare.play(window.danceStep % 3 === 0 ? "play" : "dance"); return }
            if (!window.steps) {
                if (!window.music && Math.random() < 0.5) {
                    hare.play(Life.phase(window.pet, window.now) === "digging" ? "dig" : Math.random() < 0.5 ? "sniff" : "blink")
                    return
                }
                window.steps = 2 + Math.floor(Math.random() * 4)
                if (Math.random() < 0.3) window.direction *= -1
                const off = window.distance - window.pet.home * window.limit      // it stays about where you put it
                if (window.pet.home >= 0 && Math.abs(off) > 200) window.direction = off > 0 ? -1 : 1
            }
            window.strayed = true
            if (window.distance <= 0) window.direction = 1
            else if (window.distance >= window.limit) window.direction = -1
            window.steps--
            hare.play(window.limit > 0 ? "walk" : "hop")
        }
    }
    // In your hand, and while it falls, it is drawn on a surface over the whole desktop (HareFlight.qml); this one stays small
    // and where it is, and keeps the pointer. `landing`: it stands here again and the other surface is about to go.
    property bool roams: false
    property bool landing: false
    readonly property real homeX: leftSide ? inset + distance : (screen ? screen.width : 0) - inset - distance - hare.width
    property real handX: 0
    property real handY: 0
    readonly property real ground: (screen ? screen.height : 0) - 14 - floor - hare.height
    function pick() {
        stopWalking()
        landing = false
        handX = homeX
        handY = ground - (lift > 0 ? lift - 14 : 0)
        roams = true
        hare.held = true
    }
    function drop() { hare.held = false; fall.restart() }
    function landed() {
        distance = Math.max(0, Math.min(limit, leftSide ? handX - inset : screen.width - handX - hare.width - inset))
        strayed = true
        roams = false
        landing = true
        save(Object.assign({}, pet, { home: limit > 0 ? distance / limit : -1 }))
    }
    Timer { running: window.landing; interval: 120; onTriggered: { window.landing = false; hare.play("sniff") } }
    LazyLoader {
        id: flight
        active: window.roams || window.landing
        HareFlight { screen: window.screen; sprite: hare; handX: window.handX; handY: window.handY }
    }
    NumberAnimation { id: fall; target: window; property: "handY"; to: window.ground; easing.type: Easing.InQuad
                      duration: Config.reducedMotion ? 0 : 60 + 14 * Math.sqrt(Math.max(0, window.ground - window.handY)); onFinished: window.landed() }
    anchors { bottom: true; left: window.leftSide; right: !window.leftSide }
    margins { left: window.inset + window.distance; right: window.inset + window.distance; bottom: (window.lift > 0 ? 0 : 14) + window.floor }
    property bool expanded: false
    implicitWidth: hare.implicitWidth + (grown ? chore.cells * hare.pixel : 0)
    implicitHeight: hare.implicitHeight + lift
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    mask: Region { item: window.expanded ? null : hit; Region { item: window.working ? tap : null } }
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
    HareChore {
        id: chore
        anchors.fill: parent
        visible: hare.visible && window.working
        pixel: hare.pixel
        still: Config.reducedMotion
        mirrored: window.leftSide
        working: window.working
        under: 14 + 18 * hare.pixel
    }
    MouseArea {                                        // the kettle, the hole and what hangs over it
        id: tap
        enabled: window.working
        anchors { top: parent.top; bottom: parent.bottom; left: window.leftSide ? hare.right : parent.left; right: window.leftSide ? parent.right : hare.left }
        cursorShape: Qt.PointingHandCursor
        Accessible.role: Accessible.Button
        Accessible.name: chore.kind === "rod" ? (chore.over ? "Show the downloaded file" : "Open the downloads") : (chore.over ? "Open the job that ended" : "Open the jobs")
        Accessible.onPressAction: chore.open()
        onClicked: chore.open()
    }
    HareSprite {
        id: hare
        anchors { bottom: parent.bottom; bottomMargin: window.lift; left: window.leftSide ? parent.left : undefined; right: window.leftSide ? undefined : parent.right }
        busy: window.working
        stands: window.working && chore.over
        visible: !window.expanded && !today.away       // it is down there now
        head: window.worn.head
        body: window.worn.body
        dye: Config.hareDye
        opacity: window.roams && flight.item && flight.item.there ? 0 : 1
        pixel: Math.max(2, Math.min(6, Config.hareSize))
        facingLeft: window.working ? !window.leftSide : window.leftSide ? window.direction < 0 : window.direction > 0
        onFrameChanged: {
            if (pose !== "walk" || !window.freeToMove || frame < 2 || frame > 6) return
            window.distance = Math.max(0, Math.min(window.limit, window.distance + window.direction * [1, 3, 4, 3, 1][frame - 2] * pixel * (window.bound >= 0 ? 3 : 1)))
            if (window.bound >= 0 && (window.distance - window.bound) * window.direction > 0) window.distance = window.bound
        }
        still: Config.reducedMotion
        sleeping: window.asleep
    }
    HareTouch {
        id: hit
        anchors.fill: hare
        anchors.topMargin: (hare.sleeping ? 26 : 6) * hare.pixel
        anchors.leftMargin: 3 * hare.pixel
        anchors.rightMargin: 3 * hare.pixel
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        property real gripX: 0
        property real gripY: 0
        property bool dragged: false
        onStroked: window.care("stroke")
        onPressed: ev => { dragged = false; gripX = ev.x + x - hare.x; gripY = ev.y + y - hare.y }
        onPositionChanged: ev => {
            if (!(pressedButtons & Qt.LeftButton) || window.expanded) return
            if (!dragged) {
                if (Math.hypot(ev.x + x - hare.x - gripX, ev.y + y - hare.y - gripY) < 10) return
                dragged = true
                window.pick()
            } else {                                   // this surface does not move, so the pointer is counted from where it stands
                const at = { x: window.homeX - hare.x + ev.x + x, y: window.screen.height - window.margins.bottom - window.height + ev.y + y }, from = window.inset + (window.leftSide ? 0 : window.limit)
                const least = window.leftSide ? window.inset : window.screen.width - from - hare.width
                window.handX = Math.max(least, Math.min(least + window.limit, at.x - gripX))
                window.handY = Math.max(0, Math.min(window.ground, at.y - gripY))
            }
        }
        onReleased: if (dragged) window.drop()
        onCanceled: if (dragged) window.drop()
        Accessible.role: Accessible.Button
        Accessible.name: "Open " + (Config.hareName.trim() || "the rabbit") + "'s burrow"
        Accessible.onPressAction: window.toggle()
        onContainsMouseChanged: Ui.middleHover(hit, containsMouse, () => window.care("give"))
        onClicked: ev => {
            if (dragged) return
            if (ev.button === Qt.MiddleButton) window.care("give")
            else window.toggle()
        }
    }
}
