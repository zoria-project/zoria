// CartScreen.qml — CART's window (services/Cart.qml): the whole screen, on the overlay layer, taking the keyboard.
//
//   pivots   home · games · music · video · pictures · apps · settings, in large thin words along the top; the one you
//            are on is bright, the rest dim and run off the edge. Q / E, Tab, Page Up / Down or the shoulder buttons
//            change pivot; walking off the left or right end of a page does too.
//   tiles    flat blocks under the pivots, walked by where they stand (arrows or the D-pad), opened with Enter / A.
//   back     Esc, Backspace or B: to home, and from home back to the desktop. F10, Menu or the guide button leave at once.
//   X        play / pause wherever you are; the music pivot is the now-playing screen with the queue beside it.
//   Y        the search (Open work 7.7): games, applications and files, typed on the keyboard on screen (CartKeyboard)
//            or the real one; Start on the keyboard is done, and the hits are tiles like the rest.
//   menu     Select, Start, the Menu key or M: the quick menu at the side (CartSide: volume, brightness, performance,
//            sleep, leave); Start on a game's cover: that game's gamescope choice. A long press on the guide button
//            asks to sleep in a session that starts in CART, else it opens the quick menu.
//
// Keys go through Cart.key(), which drops Steam's echo of the pad (Steam Input's desktop layout) while a pad is there.
//
// One colour: the theme's accent. The rest is the theme's ink on a darkened ground, so CART follows the preset.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: win
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    visible: Cart.active
    color: ground
    WlrLayershell.namespace: "zoria-cart"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    // one unit: a 900-line design, scaled to the screen's height (a 1080p television: 1.2)
    readonly property real u: Math.max(0.5, height / 900)
    readonly property real margin: 80 * u
    readonly property color ground: Qt.tint(Qt.darker(Theme.bg, 1.6), Qt.rgba(0, 0, 0, 0.35))
    readonly property color dim: Qt.tint(Theme.fg, Qt.rgba(Theme.bg.r, Theme.bg.g, Theme.bg.b, 0.45))
    readonly property color faint: Qt.tint(Theme.fg, Qt.rgba(Theme.bg.r, Theme.bg.g, Theme.bg.b, 0.8))
    readonly property int anim: Theme.anim > 0 ? 220 : 0

    onVisibleChanged: if (visible) { keys.forceActiveFocus(); Qt.callLater(win.ensureFocus) }
    Component.onCompleted: { keys.forceActiveFocus(); Qt.callLater(win.ensureFocus) }

    SystemClock { id: clock; precision: SystemClock.Minutes }

    // ---------------------------------------------------------------- moving between tiles
    function tiles() {
        const out = []
        const page = pageLoader.item
        if (!page) return out
        const walk = it => {
            for (const c of it.children) {
                if (!c.visible) continue
                if (c.isCartTile === true) { if (c.selectable) out.push(c) }
                else walk(c)
            }
        }
        walk(page.contentItem || page)
        return out
    }
    function tileByKey(k) { return tiles().find(t => t.tileKey === k) || null }
    function rectOf(t) {
        const page = pageLoader.item
        const p = t.mapToItem(page.contentItem || page, 0, 0)
        return { x: p.x, y: p.y, w: t.width, h: t.height, cx: p.x + t.width / 2, cy: p.y + t.height / 2 }
    }
    function ensureFocus() {
        if (!Cart.active) return
        const all = tiles()
        if (!all.length) { Cart.focusKey = ""; return }
        if (!all.some(t => t.tileKey === Cart.focusKey)) Cart.focusKey = (all.find(t => t.primary) || all[0]).tileKey
        reveal()
    }
    // the nearest tile that way: only tiles that start past the focused one's edge count; the gap along the move, plus
    // twice the gap across it (none when they overlap), plus a little for the centres being off line
    function move(dir) {
        const all = tiles()
        const cur = tileByKey(Cart.focusKey)
        if (!cur) { ensureFocus(); return false }
        const a = rectOf(cur), eps = 2
        let best = null, bestScore = 1e12
        for (const t of all) {
            if (t === cur) continue
            const b = rectOf(t)
            let along, side, off
            if (dir === "right") along = b.x - (a.x + a.w)
            else if (dir === "left") along = a.x - (b.x + b.w)
            else if (dir === "down") along = b.y - (a.y + a.h)
            else along = a.y - (b.y + b.h)
            if (along < -eps) continue
            if (dir === "right" || dir === "left") {
                side = Math.max(0, Math.max(a.y, b.y) - Math.min(a.y + a.h, b.y + b.h))
                off = Math.abs(b.y - a.y)
            } else {
                side = Math.max(0, Math.max(a.x, b.x) - Math.min(a.x + a.w, b.x + b.w))
                off = Math.abs(b.x - a.x)
            }
            const score = Math.max(0, along) + side * 2 + off * 0.1
            if (score < bestScore) { bestScore = score; best = t }
        }
        if (best) { Cart.focusKey = best.tileKey; reveal(); return true }
        if (Cart.searching) return false
        if (dir === "right") Cart.step(1)
        else if (dir === "left") Cart.step(-1)
        return false
    }
    // keep the focused tile on screen: the page slides sideways under it
    function reveal() {
        const page = pageLoader.item
        const t = tileByKey(Cart.focusKey)
        if (!page || !t || page.contentWidth === undefined) return
        const r = rectOf(t)
        const room = page.width
        let x = page.contentX
        if (r.x + r.w + margin > x + room) x = r.x + r.w + margin - room
        if (r.x - margin < x) x = r.x - margin
        page.contentX = Math.max(0, Math.min(x, Math.max(0, page.contentWidth - room)))
    }
    // the WAKE tile (ROADMAP 187): how a USB pad gets leave to wake the machine, the same root step install.sh takes
    function padWakeHow() {
        const rule = Quickshell.shellPath("integrations/udev/70-zoria-pad-wake.rules")
        return "Run ./install.sh --pad-wake (it asks before sudo), or: sudo install -Dm644 " + rule
            + " /etc/udev/rules.d/70-zoria-pad-wake.rules && sudo udevadm control --reload && "
            + "sudo udevadm trigger --action=change --subsystem-match=input --property-match=ID_INPUT_JOYSTICK=1"
            + (Cart.padWake === "blocked" ? ". The firmware may need Wake on USB switched on too." : "")
    }
    // what A / Enter does on a tile whose page is drawn from a list (a function in a list model does not survive it)
    function doAction(k) {
        k = String(k || "")
        if (k.indexOf("q:") === 0) { Cart.goTo(k.slice(2)); return }
        if (k.indexOf("m:") === 0) { Cart.playLocal(parseInt(k.slice(2))); return }
        if (k.indexOf("p:") === 0) { const p = Media.players.find(x => x.dbusName === k.slice(2)); if (p) Media.pin(p); return }
        switch (k) {
        case "music:prev": if (Cart.localMode) Cart.localStep(-1); else Media.previous(); break
        case "music:play": if (Cart.localMode) Cart.localToggle(); else Media.toggle(); break
        case "music:next": if (Cart.localMode) Cart.localStep(1); else Media.next(); break
        case "music:player": Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/app.sh"), "music"]); break
        case "set:game": Game.toggle(); break
        case "set:seans": Cinema.toggle(); break
        case "set:dnd": Notifs.dnd = !Notifs.dnd; break
        case "set:volup": Audio.step(0.05); break
        case "set:voldown": Audio.step(-0.05); break
        case "set:mute": Audio.toggleMute(); break
        case "set:tuner": Cart.close(); Panels.setOpen("cfg", true); break
        case "set:leave": Cart.close(); break
        case "set:gamescope": Settings.setConfig("cartGamescope", !Config.cartGamescope); break
        case "set:menu": Cart.openSide("quick"); break
        case "set:wake": Cart.say(win.padWakeHow()); break
        }
    }
    function accept() {
        const t = tileByKey(Cart.focusKey)
        if (t && typeof t.run === "function") t.run()
    }
    function back() {
        if (Cart.pivot !== 0) Cart.setPivot(0)
        else Cart.close()
    }
    function act(word) {
        if (Cart.side !== "") { sideAct(word); return }           // the menu at the side takes every word
        if (word === "guidelong") { Cart.openSide(Cart.sessionCart ? "sleep" : "quick"); return }
        if (word === "select") { Cart.openSide("quick"); return }
        if (Cart.viewing) {                                     // a video or a picture in front takes the rest
            if (word === "menu") Cart.openSide("quick"); else viewer.act(word)
            return
        }
        if (Cart.searching) { searchAct(word); return }
        switch (word) {
        case "up": case "down": case "left": case "right": move(word); break
        case "accept": accept(); break
        case "back": back(); break
        case "next": Cart.step(1); break
        case "prev": Cart.step(-1); break
        case "x": Cart.playToggle(); break
        case "y": Cart.startSearch(); break
        case "home": Cart.setPivot(0); break
        case "menu": menu(); break
        case "leave": Cart.close(); break
        }
    }
    // Start: a game's own gamescope choice on a cover, else the quick menu
    function menu() {
        const k = Cart.focusKey
        const id = k.indexOf("game:") === 0 ? k.slice(5) : k.indexOf("s:game:") === 0 ? k.slice(7) : ""
        Cart.openSide(id !== "" ? "game" : "quick", id)
    }

    // ---------------------------------------------------------------- the search (Open work 7.7)
    function searchAct(word) {
        if (word === "y") { Cart.endSearch(); return }
        if (Cart.typing) {
            if (!osk.act(word) && word === "leave") Cart.close()
            return
        }
        switch (word) {
        case "up": if (!move("up")) Cart.typing = true; break
        case "down": if (!move("down")) Cart.typing = true; break
        case "left": case "right": move(word); break
        case "accept": accept(); break
        case "back": Cart.typing = true; break
        case "menu": if (Cart.focusKey.indexOf("s:game:") === 0) menu(); else Cart.typing = true; break
        case "x": Cart.playToggle(); break
        case "home": Cart.endSearch(); Cart.setPivot(0); break
        case "leave": Cart.close(); break
        }
    }
    function typeText(t) { Cart.setQuery(Cart.query + t) }
    function eraseText() { if (Cart.query === "") Cart.endSearch(); else Cart.setQuery(Cart.query.slice(0, -1)) }
    function searchDone() {
        if (!Cart.results.length) return
        Cart.typing = false
        Cart.focusKey = Cart.results[0].key
        Qt.callLater(win.ensureFocus)
    }

    // ---------------------------------------------------------------- the menu at the side (Open work 7.7)
    readonly property var fpsSteps: [0, 30, 40, 45, 60, 72, 90, 120, 144]
    readonly property var scales: ["fit", "stretch", "integer"]
    readonly property var sideGameItem: Cart.side === "game" ? (Cart.games.find(g => g.appid === Cart.sideGame) || null) : null
    readonly property var sideRows: {
        if (Cart.side === "quick") {
            return [
                { k: "vol", label: "volume", value: Audio.ready ? Math.round(Audio.volume * 100) + "%" : "no output", adjust: Audio.ready, off: !Audio.ready },
                { k: "bright", label: "brightness", value: Display.brightnessAvailable ? Math.round(Display.brightness * 100) + "%" : "not here",
                  adjust: Display.brightnessAvailable, off: !Display.brightnessAvailable },
                { k: "profile", label: "performance", value: Cart.profile !== "" ? Cart.profile : "no profiles", adjust: Cart.profile !== "", off: Cart.profile === "" },
                { k: "gamescope", label: "gamescope", value: Config.cartGamescope ? "on" : "off", adjust: true },
                { k: "sleep", label: "sleep" },
                { k: "leave", label: Cart.sessionCart ? "to the desktop" : "leave CART" }
            ]
        }
        if (Cart.side === "game") {
            const o = Cart.gameOpts(Cart.sideGame)
            return [
                { k: "gs", label: "gamescope", value: (o.on ? "on" : "off") + (o.own ? "" : "  (default)"), adjust: true },
                { k: "full", label: "full screen", value: o.full ? "yes" : "no", adjust: true, off: !o.on },
                { k: "scale", label: "scaling", value: o.scale, adjust: true, off: !o.on },
                { k: "fps", label: "frame limit", value: o.fps > 0 ? o.fps + " fps" : "none", adjust: true, off: !o.on },
                { k: "reset", label: "use the defaults", off: !o.own },
                { k: "play", label: "play" }
            ]
        }
        if (Cart.side === "sleep") return [{ k: "sleep", label: "sleep now" }, { k: "cancel", label: "stay awake" }]
        return []
    }
    function step(list, v, by) { const i = list.indexOf(v); return list[((i < 0 ? 0 : i) + by + list.length) % list.length] }
    function sideChange(i, by) {
        const r = sideRows[i]
        if (!r) return
        const id = Cart.sideGame, o = Cart.gameOpts(id)
        switch (r.k) {
        case "vol": Audio.step(0.05 * by); break
        case "bright": if (Display.brightnessAvailable) Display.setBrightness(Display.brightness + 0.05 * by); break
        case "profile": Cart.setProfile(step(Cart.profiles, Cart.profile, by)); break
        case "gamescope": Settings.setConfig("cartGamescope", !Config.cartGamescope); break
        case "gs": Cart.setGameOpt(id, "on", !o.on); break
        case "full": Cart.setGameOpt(id, "full", !o.full); break
        case "scale": Cart.setGameOpt(id, "scale", step(scales, o.scale, by)); break
        case "fps": Cart.setGameOpt(id, "fps", step(fpsSteps, o.fps, by)); break
        }
    }
    function sidePick(i) {
        Cart.sideRow = i
        const r = sideRows[i]
        if (!r) return
        switch (r.k) {
        case "sleep": if (Cart.side === "sleep") Cart.suspend(); else Cart.openSide("sleep"); break
        case "cancel": Cart.closeSide(); break
        case "leave": Cart.close(); break
        case "reset": Cart.resetGameOpts(Cart.sideGame); break
        case "play": { const g = win.sideGameItem; Cart.closeSide(); if (g) Cart.play(g); break }
        default: if (r.adjust) sideChange(i, 1)
        }
    }
    function sideAct(word) {
        const n = sideRows.length
        switch (word) {
        case "up": Cart.sideRow = (Cart.sideRow - 1 + n) % n; break
        case "down": Cart.sideRow = (Cart.sideRow + 1) % n; break
        case "left": sideChange(Cart.sideRow, -1); break
        case "right": sideChange(Cart.sideRow, 1); break
        case "accept": sidePick(Cart.sideRow); break
        case "back": case "select": case "menu": case "y": Cart.closeSide(); break
        case "leave": Cart.close(); break
        case "x": Cart.playToggle(); break
        }
    }
    Connections { target: Cart; function onCommand(word) { win.act(word) } }
    Connections {
        target: Cart
        function onPivotChanged() { Qt.callLater(win.ensureFocus) }
        function onGamesChanged() { Qt.callLater(win.ensureFocus) }
        function onPicturesChanged() { Qt.callLater(win.ensureFocus) }
        function onVideosChanged() { Qt.callLater(win.ensureFocus) }
        function onQueueChanged() { Qt.callLater(win.ensureFocus) }
        function onResultsChanged() { Qt.callLater(win.ensureFocus) }
    }
    Connections { target: Media; function onHasPlayerChanged() { Qt.callLater(win.ensureFocus) } }

    Item {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            const k = ev.key
            const shift = ev.modifiers & Qt.ShiftModifier
            const ctrl = ev.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)
            // typing into the search: letters are text there (the real keyboard beside the one on screen)
            if (Cart.searching && Cart.side === "" && !Cart.viewing && !ctrl) {
                if (k === Qt.Key_Backspace) { win.eraseText(); ev.accepted = true; return }
                if (k === Qt.Key_Escape) { Cart.endSearch(); ev.accepted = true; return }
                if ((k === Qt.Key_Return || k === Qt.Key_Enter) && Cart.typing) { win.searchDone(); ev.accepted = true; return }
                if (ev.text !== "" && ev.text.charCodeAt(0) >= 32 && ev.text.charCodeAt(0) !== 0x7f && k !== Qt.Key_Tab) {
                    Cart.typing = true
                    win.typeText(ev.text)
                    ev.accepted = true
                    return
                }
            }
            if (k === Qt.Key_Left) Cart.key("left")
            else if (k === Qt.Key_Right) Cart.key("right")
            else if (k === Qt.Key_Up) Cart.key("up")
            else if (k === Qt.Key_Down) Cart.key("down")
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) Cart.key("accept")
            else if (k === Qt.Key_Escape || k === Qt.Key_Backspace) Cart.key("back")
            else if (k === Qt.Key_Backtab || (k === Qt.Key_Tab && shift) || k === Qt.Key_PageUp || k === Qt.Key_Q) Cart.key("prev")
            else if (k === Qt.Key_Tab || k === Qt.Key_PageDown || k === Qt.Key_E) Cart.key("next")
            else if (k === Qt.Key_X || k === Qt.Key_P || k === Qt.Key_MediaTogglePlayPause) Cart.key("x")
            else if (k === Qt.Key_Y || k === Qt.Key_Slash) Cart.key("y")
            else if (k === Qt.Key_Home) Cart.key("home")
            else if (k === Qt.Key_Menu) Cart.key("menu")
            else if (k === Qt.Key_M) Cart.key("select")
            else if (k === Qt.Key_F10) Cart.key("leave")
            else if (k === Qt.Key_MediaNext) { if (Cart.localTrack) Cart.localStep(1); else Media.next() }
            else if (k === Qt.Key_MediaPrevious) { if (Cart.localTrack) Cart.localStep(-1); else Media.previous() }
            else return
            ev.accepted = true
        }
    }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: win.act("back") }

    // ---------------------------------------------------------------- the ground: the pivot's name, huge and faint
    Text {
        x: win.width - width + 30 * win.u
        y: win.height - height * 0.86
        textFormat: Text.PlainText
        text: Cart.searching ? "search" : Cart.pivotName
        color: Qt.tint(win.ground, Qt.rgba(Theme.fg.r, Theme.fg.g, Theme.fg.b, 0.03))
        font.family: CartStyle.face
        font.pixelSize: Math.round(330 * win.u)
        font.weight: Font.Thin
        font.letterSpacing: -6 * win.u
    }

    // ---------------------------------------------------------------- the head: the word, the clock, the pad
    Text {
        x: win.margin; y: 34 * win.u
        text: "CART"
        color: Theme.accent
        font.family: CartStyle.face
        font.pixelSize: Math.round(17 * win.u)
        font.weight: Font.DemiBold
        font.letterSpacing: 5 * win.u
    }
    Row {
        anchors { right: parent.right; rightMargin: 60 * win.u }
        y: 28 * win.u
        spacing: 16 * win.u
        Text {
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            text: Cart.pad !== "" ? CartStyle.gGamepad : ""
            visible: text !== ""
            color: win.dim
            font.family: CartStyle.glyphs
            font.pixelSize: Math.round(24 * win.u)
        }
        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            text: Qt.formatTime(clock.date, "HH:mm")
            color: Theme.fg
            font.family: CartStyle.face
            font.pixelSize: Math.round(22 * win.u)
            font.weight: Font.Light
        }
    }

    // ---------------------------------------------------------------- the pivots
    Item {
        id: pivotBand
        x: 0; y: 72 * win.u
        width: win.width; height: 100 * win.u
        clip: true
        Text {
            visible: Cart.searching
            x: win.margin - 8 * win.u
            text: "search"
            color: Theme.fg
            font.family: CartStyle.face
            font.pixelSize: Math.round(84 * win.u)
            font.weight: Font.ExtraLight
        }
        Row {
            visible: !Cart.searching
            id: pivotRow
            spacing: 44 * win.u
            x: win.margin - 8 * win.u - (pivotRep.itemAt(Cart.pivot) ? pivotRep.itemAt(Cart.pivot).x : 0)
            Behavior on x { NumberAnimation { duration: win.anim; easing.type: Easing.OutCubic } }
            Repeater {
                id: pivotRep
                model: Cart.pivots
                Text {
                    required property string modelData
                    required property int index
                    textFormat: Text.PlainText
                    text: modelData
                    color: index === Cart.pivot ? Theme.fg : win.faint
                    opacity: index < Cart.pivot ? 0.35 : 1
                    font.family: CartStyle.face
                    font.pixelSize: Math.round(84 * win.u)
                    font.weight: Font.ExtraLight
                    Behavior on color { ColorAnimation { duration: win.anim } }
                }
            }
        }
    }

    // ---------------------------------------------------------------- the page
    Loader {
        id: pageLoader
        x: 0; y: 214 * win.u
        width: win.width
        height: 520 * win.u
        sourceComponent: Cart.searching ? searchPage : [homePage, gamesPage, musicPage, videoPage, picturesPage, appsPage, settingsPage][Cart.pivot]
        onLoaded: {
            slide.restart()
            Qt.callLater(win.ensureFocus)
        }
        ParallelAnimation {
            id: slide
            NumberAnimation { target: pageLoader; property: "opacity"; from: 0; to: 1; duration: win.anim }
            NumberAnimation { target: pageLoader; property: "x"; from: 70 * win.u; to: 0; duration: win.anim; easing.type: Easing.OutCubic }
        }
    }

    // the caption: names the focused tile when it is only a picture (a game's cover, a photo)
    Column {
        x: win.margin
        y: pageLoader.y + pageLoader.height + 18 * win.u
        width: win.width - 2 * win.margin
        spacing: 2 * win.u
        readonly property var tile: { Cart.focusKey; Cart.pivot; return win.tileByKey(Cart.focusKey) }
        visible: !!tile && tile.artOnly && !Cart.searching
        Text {
            width: parent.width
            textFormat: Text.PlainText
            text: parent.tile ? parent.tile.label : ""
            color: Theme.fg
            elide: Text.ElideRight
            font.family: CartStyle.face
            font.pixelSize: Math.round(30 * win.u)
            font.weight: Font.Light
        }
        Text {
            width: parent.width
            textFormat: Text.PlainText
            text: parent.tile ? parent.tile.sub : ""
            color: win.dim
            elide: Text.ElideRight
            font.family: CartStyle.face
            font.pixelSize: Math.round(16 * win.u)
        }
    }

    // ---------------------------------------------------------------- the hints: the pad's buttons, or the keys
    Row {
        x: win.margin
        anchors { bottom: parent.bottom; bottomMargin: 40 * win.u }
        spacing: 34 * win.u
        Repeater {
            model: {
                const pad = Cart.pad !== ""
                if (Cart.searching && Cart.typing)
                    return pad ? [{ k: "A", t: "type" }, { k: "B", t: "rub out" }, { k: "X", t: "space" }, { k: "LB", t: "shift" },
                                  { k: "\u2261", t: "done" }, { k: "Y", t: "close" }]
                               : [{ k: "type", t: "the words" }, { k: "\u232b", t: "rub out" }, { k: "Enter", t: "done" }, { k: "Esc", t: "close" }]
                if (Cart.searching)
                    return [{ k: pad ? "A" : "Enter", t: "open" }, { k: pad ? "B" : "\u2191", t: "the keyboard" }, { k: pad ? "Y" : "Esc", t: "close" }]
                return [
                    { k: pad ? "A" : "Enter", t: "open" },
                    { k: pad ? "B" : "Esc", t: Cart.pivot === 0 ? "desktop" : "home" },
                    { k: pad ? "LB  RB" : "Q  E", t: "pivots" },
                    { k: "X", t: Cart.anyPlaying ? "pause" : "play" },
                    { k: "Y", t: "search" },
                    { k: pad ? "\u2261" : "M", t: "menu" }
                ].concat([{ k: pad ? "\u25c9" : "F10", t: "leave" }])
            }
            CartHint {
                required property var modelData
                u: win.u
                key: modelData.k
                label: modelData.t
            }
        }
    }

    // ================================================================ pages
    // A page is a Flickable (it slides sideways under the focus) whose tiles stand where they like.
    function ago(t) {
        if (!t) return "never played"
        const d = (Date.now() / 1000 - t) / 86400
        return d < 1 ? "played today" : d < 2 ? "played yesterday" : d < 30 ? "played " + Math.floor(d) + " days ago"
            : "played " + Qt.formatDate(new Date(t * 1000), "d MMMM yyyy")
    }
    readonly property var siphonFirst: Downloads.jobs.find(j => Downloads.isActive(j)) || Downloads.jobs.find(j => j.status === "queued") || null

    Component {
        id: homePage
        Flickable {
            interactive: false
            contentWidth: homeLay.width + win.margin
            Behavior on contentX { NumberAnimation { duration: win.anim; easing.type: Easing.OutCubic } }
            Item {
                id: homeLay
                x: win.margin
                width: 520 * win.u + 12 * win.u + 412 * win.u + 12 * win.u + 420 * win.u
                height: 520 * win.u
                CartTile {
                    tileKey: "home:continue"
                    u: win.u; focused: Cart.focusKey === tileKey
                    width: 520 * win.u; height: 420 * win.u
                    lit: true
                    primary: true
                    artBand: true
                    kicker: Cart.lastGame ? "CONTINUE" : "STEAM"
                    art: Cart.lastGame ? Cart.lastGame.wide : ""
                    label: Cart.lastGame ? Cart.lastGame.name : (Cart.games.length ? "your games" : "no games found")
                    sub: Cart.lastGame ? "Steam · " + win.ago(Cart.lastGame.last)
                       : Cart.games.length ? Cart.games.length + " in the library" : (Cart.gamesLoaded ? "Steam has nothing installed here" : "looking…")
                    labelSize: 44 * win.u
                    glyph: Cart.lastGame ? "" : CartStyle.gSteam
                    run: () => { if (Cart.lastGame) Cart.play(Cart.lastGame); else Cart.setPivot("games") }
                }
                Grid {
                    x: 532 * win.u
                    columns: 2
                    spacing: 12 * win.u
                    Repeater {
                        model: [
                            { k: "games", g: CartStyle.gGamepad, s: Cart.games.length ? Cart.games.length + " games" : "the Steam library" },
                            { k: "music", g: CartStyle.gMusic, s: Media.playing ? "playing" : "now playing" },
                            { k: "video", g: CartStyle.gVideo, s: Cart.videos.length ? Cart.videos.length + " newest" : "your videos" },
                            { k: "pictures", g: CartStyle.gPicture, s: Cart.pictures.length ? Cart.pictures.length + " newest" : "your pictures" }
                        ]
                        CartTile {
                            required property var modelData
                            tileKey: "home:" + modelData.k
                            u: win.u; focused: Cart.focusKey === tileKey
                            width: 200 * win.u; height: 204 * win.u
                            glyph: modelData.g
                            label: modelData.k
                            sub: modelData.s
                            labelSize: 26 * win.u
                            run: () => Cart.setPivot(modelData.k)
                        }
                    }
                }
                Column {
                    x: (532 + 412 + 12) * win.u
                    spacing: 12 * win.u
                    CartTile {
                        tileKey: "home:siphon"
                        u: win.u; focused: Cart.focusKey === tileKey
                        width: 420 * win.u; height: 204 * win.u
                        kicker: "SIPHON"
                        glyph: ""
                        label: Downloads.runningCount + Downloads.queuedCount > 0
                               ? (Downloads.runningCount ? Downloads.runningCount + " downloading" : "") + (Downloads.runningCount && Downloads.queuedCount ? ", " : "")
                                 + (Downloads.queuedCount ? Downloads.queuedCount + " waiting" : "")
                               : "the download queue"
                        sub: win.siphonFirst ? win.siphonFirst.title + (win.siphonFirst.pct >= 0 ? " · " + Math.round(win.siphonFirst.pct) + "%" : "")
                             : "nothing is downloading"
                        run: () => { Cart.close(); Panels.setOpen("dl", true) }
                    }
                    CartTile {
                        tileKey: "home:desktop"
                        u: win.u; focused: Cart.focusKey === tileKey
                        width: 420 * win.u; height: 204 * win.u
                        kicker: "DESKTOP"
                        label: "back to the desktop"
                        sub: "everything stays as you left it"
                        run: () => Cart.close()
                    }
                }
                // what is playing, a strip under the tiles: it opens the music pivot
                CartTile {
                    tileKey: "home:playing"
                    u: win.u; focused: Cart.focusKey === tileKey
                    y: 444 * win.u
                    width: 640 * win.u; height: 68 * win.u
                    fill: "transparent"
                    run: () => Cart.setPivot("music")
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 6 * win.u
                        spacing: 16 * win.u
                        Rectangle {
                            width: 56 * win.u; height: 56 * win.u
                            color: Qt.tint(Theme.bg, Qt.rgba(1, 1, 1, 0.09))
                            Image {
                                anchors.fill: parent
                                source: Media.hasPlayer ? Media.art : ""
                                visible: status === Image.Ready
                                fillMode: Image.PreserveAspectCrop
                                sourceSize.width: 112
                                asynchronous: true
                            }
                            Text {
                                anchors.centerIn: parent
                                visible: !Media.hasPlayer || Media.art === ""
                                textFormat: Text.PlainText
                                text: CartStyle.gMusic
                                color: win.dim
                                font.family: CartStyle.glyphs
                                font.pixelSize: Math.round(24 * win.u)
                            }
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 330 * win.u
                            Text {
                                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                                width: parent.width
                                textFormat: Text.PlainText
                                text: Cart.localTrack ? Cart.localTrack.name : Media.hasTrack ? (Media.title || "untitled") : Cart.music.length ? "your music" : "nothing is playing"
                                color: Theme.fg; elide: Text.ElideRight
                                font.family: CartStyle.face; font.pixelSize: Math.round(19 * win.u); font.weight: Font.Light
                            }
                            Text {
                                width: parent.width
                                textFormat: Text.PlainText
                                text: Cart.localTrack ? [Cart.localTrack.album, "CART"].filter(s => !!s).join(" · ")
                                    : Media.hasTrack ? [Media.artist, Media.active.identity].filter(s => !!s).join(" · ")
                                    : Cart.music.length ? Cart.music.length + " tracks, played here" : "music, a film, anything with a player"
                                color: win.dim; elide: Text.ElideRight
                                font.family: CartStyle.face; font.pixelSize: Math.round(14 * win.u)
                            }
                        }
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: Media.hasTrack && Media.len > 0
                            width: 200 * win.u; height: Math.max(2, 3 * win.u)
                            color: Qt.tint(Theme.bg, Qt.rgba(1, 1, 1, 0.14))
                            Rectangle { width: parent.width * Media.frac; height: parent.height; color: Theme.accent }
                        }
                    }
                }
            }
        }
    }

    // ---- games: Big Picture first, then the library as covers, most recently played first, in two rows
    Component {
        id: gamesPage
        Flickable {
            id: gp
            interactive: false
            readonly property real cw: 176 * win.u
            readonly property real ch: 254 * win.u
            readonly property real gap: 12 * win.u
            contentWidth: win.margin * 2 + 300 * win.u + gap + Math.ceil(Cart.games.length / 2) * (cw + gap)
            Behavior on contentX { NumberAnimation { duration: win.anim; easing.type: Easing.OutCubic } }
            Item {
                x: win.margin
                width: gp.contentWidth; height: gp.height
                CartTile {
                    tileKey: "games:bigpicture"
                    u: win.u; focused: Cart.focusKey === tileKey
                    width: 300 * win.u; height: gp.ch * 2 + gp.gap
                    lit: true
                    kicker: "STEAM"
                    glyph: CartStyle.gSteam
                    label: "Big Picture"
                    sub: "the whole store and library, for the pad"
                    labelSize: 38 * win.u
                    run: () => Cart.bigPicture()
                }
                Repeater {
                    model: Cart.games
                    CartTile {
                        required property var modelData
                        required property int index
                        tileKey: "game:" + modelData.appid
                        u: win.u; focused: Cart.focusKey === tileKey
                        x: 300 * win.u + gp.gap + Math.floor(index / 2) * (gp.cw + gp.gap)
                        y: (index % 2) * (gp.ch + gp.gap)
                        width: gp.cw; height: gp.ch
                        art: modelData.tall || modelData.wide
                        artOnly: art !== ""
                        label: modelData.name
                        labelSize: 22 * win.u
                        sub: win.ago(modelData.last) + (Cart.gameOpts(modelData.appid).on ? " \u00b7 in gamescope" : "") + (Cart.pad !== "" ? "    \u2261 options" : "    Menu key: options")
                        glyph: art === "" ? CartStyle.gGamepad : ""
                        run: () => Cart.play(modelData)
                    }
                }
                Text {
                    visible: Cart.gamesLoaded && Cart.games.length === 0
                    x: 340 * win.u; y: 40 * win.u
                    width: 700 * win.u
                    wrapMode: Text.Wrap
                    text: "No Steam games are installed here. Big Picture opens Steam itself."
                    color: win.dim
                    font.family: CartStyle.face; font.pixelSize: Math.round(30 * win.u); font.weight: Font.Light
                }
            }
        }
    }

    // ---- music: the now-playing screen, the controls under the track, the queue at the right
    Component {
        id: musicPage
        Flickable {
            id: mp
            interactive: false
            contentWidth: width
            readonly property var others: Media.players.filter(p => !Media.active || p.dbusName !== Media.active.dbusName)
            // CART's own player: the Music folder, seven rows around the focused one
            readonly property int libFocus: Cart.focusKey.indexOf("m:") === 0 ? parseInt(Cart.focusKey.slice(2)) : Math.max(0, Cart.localIndex)
            readonly property int libFrom: Math.max(0, Math.min(libFocus - 3, Cart.music.length - 7))
            readonly property var rows: Cart.localMode
                ? Cart.music.slice(libFrom, libFrom + 7).map((t, i) => ({ key: "m:" + (libFrom + i), n: libFrom + i + 1, title: t.name, sub: t.album, now: libFrom + i === Cart.localIndex }))
                : Cart.queue.has && Cart.queue.tracks.length
                ? Cart.queue.tracks.map(t => ({ key: "q:" + t.id, title: t.title || "untitled", sub: t.artist, now: t.id === Cart.queue.current }))
                : others.map(p => ({ key: "p:" + p.dbusName, title: p.trackTitle || p.identity || "a player", sub: (p.trackArtist ? p.trackArtist + " · " : "") + (p.identity || ""),
                                     now: false }))
            Item {
                x: win.margin
                width: win.width - 2 * win.margin; height: mp.height
                Rectangle {
                    id: cover
                    width: 400 * win.u; height: 400 * win.u
                    y: 20 * win.u
                    color: Qt.tint(Theme.bg, Qt.rgba(1, 1, 1, 0.09))
                    Image {
                        id: coverPic
                        anchors.fill: parent
                        source: !Cart.localMode && Media.hasPlayer ? Media.art : ""
                        visible: status === Image.Ready
                        fillMode: Image.PreserveAspectCrop
                        sourceSize.width: 800
                        asynchronous: true
                    }
                    Text {
                        anchors.centerIn: parent
                        visible: !coverPic.visible
                        textFormat: Text.PlainText
                        text: CartStyle.gMusic
                        color: win.faint
                        font.family: CartStyle.glyphs
                        font.pixelSize: Math.round(120 * win.u)
                    }
                }
                Column {
                    x: 440 * win.u; y: 26 * win.u
                    width: Math.min(600 * win.u, parent.width - x - 440 * win.u)
                    spacing: 10 * win.u
                    Text {
                        text: Cart.localMode ? (Cart.localTrack ? (Cart.localPlaying ? "NOW PLAYING" : "PAUSED") : "YOUR MUSIC")
                            : Media.hasTrack ? (Media.playing ? "NOW PLAYING" : "PAUSED") : "NOTHING IS PLAYING"
                        color: Theme.accent
                        font.family: CartStyle.face; font.pixelSize: Math.round(15 * win.u); font.weight: Font.DemiBold
                        font.letterSpacing: 2.4 * win.u
                    }
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        width: parent.width
                        textFormat: Text.PlainText
                        text: Cart.localMode ? (Cart.localTrack ? Cart.localTrack.name : (Cart.music.length ? Cart.music.length + " tracks" : "no music found"))
                            : Media.hasTrack ? (Media.title || "untitled") : "start a player"
                        color: Theme.fg
                        wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                        font.family: CartStyle.face; font.pixelSize: Math.round(54 * win.u); font.weight: Font.Light
                        lineHeight: 1.02
                    }
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        width: parent.width
                        textFormat: Text.PlainText
                        text: Cart.localMode ? (Cart.localTrack ? Cart.localTrack.album : (Cart.music.length ? "from your Music folder, played here" : "put music in your Music folder"))
                            : Media.hasTrack ? [Media.artist, String(Media.active.trackAlbum || "")].filter(s => !!s).join(" — ")
                                             : "music, a film or a video in the browser all show here"
                        color: win.dim; elide: Text.ElideRight
                        font.family: CartStyle.face; font.pixelSize: Math.round(24 * win.u); font.weight: Font.Light
                    }
                    Item { width: 1; height: 26 * win.u }
                    Rectangle {
                        visible: Cart.localMode ? Cart.localLen > 0 : Media.hasTrack && Media.len > 0
                        width: parent.width; height: Math.max(2, 4 * win.u)
                        color: Qt.tint(Theme.bg, Qt.rgba(1, 1, 1, 0.14))
                        Rectangle { width: parent.width * (Cart.localMode ? (Cart.localLen > 0 ? Cart.localPos / Cart.localLen : 0) : Media.frac); height: parent.height; color: Theme.accent }
                    }
                    Item {
                        visible: Cart.localMode ? Cart.localLen > 0 : Media.hasTrack && Media.len > 0
                        width: parent.width; height: 22 * win.u
                        Text { textFormat: Text.PlainText; text: Cart.localMode ? Media.fmtTime(Cart.localPos / 1000) : Media.fmtTime(Media.pos); color: win.dim; font.family: CartStyle.face; font.pixelSize: Math.round(15 * win.u) }
                        Text { anchors.right: parent.right; textFormat: Text.PlainText; text: Cart.localMode ? Media.fmtTime(Cart.localLen / 1000) : Media.fmtTime(Media.len); color: win.dim; font.family: CartStyle.face; font.pixelSize: Math.round(15 * win.u) }
                    }
                    Item { width: 1; height: 14 * win.u }
                    Row {
                        spacing: 18 * win.u
                        Repeater {
                            model: Cart.localMode ? [
                                { k: "music:prev", g: CartStyle.gPrev, lit: false, on: Cart.music.length > 0 },
                                { k: "music:play", g: Cart.localPlaying ? CartStyle.gPause : CartStyle.gPlay, lit: true, on: Cart.music.length > 0 },
                                { k: "music:next", g: CartStyle.gNext, lit: false, on: Cart.music.length > 0 }
                            ] : Media.hasPlayer ? [
                                { k: "music:prev", g: CartStyle.gPrev, lit: false, on: Media.canPrevious() },
                                { k: "music:play", g: Media.playing ? CartStyle.gPause : CartStyle.gPlay, lit: true, on: true },
                                { k: "music:next", g: CartStyle.gNext, lit: false, on: Media.canNext() }
                            ] : [
                                { k: "music:player", g: CartStyle.gMusic, lit: true, on: true }
                            ]
                            CartTile {
                                id: ctl
                                required property var modelData
                                tileKey: modelData.k
                                u: win.u; focused: Cart.focusKey === tileKey
                                width: 76 * win.u; height: 76 * win.u
                                lit: modelData.lit
                                primary: modelData.lit
                                opacity: modelData.on ? 1 : 0.4
                                run: () => win.doAction(modelData.k || modelData.key)
                                Text {
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: modelData.g
                                    color: ctl.ink
                                    font.family: CartStyle.glyphs
                                    font.pixelSize: Math.round(34 * win.u)
                                }
                            }
                        }
                    }
                    Text {
                        visible: false
                        text: "Enter opens the music player"
                        color: win.dim
                        font.family: CartStyle.face; font.pixelSize: Math.round(16 * win.u)
                    }
                }
                // up next
                Column {
                    x: parent.width - width
                    y: 20 * win.u
                    width: 400 * win.u
                    spacing: 4 * win.u
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        text: Cart.localMode ? "YOUR MUSIC" : Cart.queue.has ? "UP NEXT" : mp.others.length ? "ALSO PLAYING" : "UP NEXT"
                        color: win.dim
                        font.family: CartStyle.face; font.pixelSize: Math.round(15 * win.u); font.weight: Font.DemiBold
                        font.letterSpacing: 2.4 * win.u
                        bottomPadding: 8 * win.u
                    }
                    Repeater {
                        model: mp.rows.slice(0, 7)
                        CartTile {
                            required property var modelData
                            required property int index
                            tileKey: modelData.key
                            u: win.u; focused: Cart.focusKey === tileKey
                            width: 400 * win.u; height: 58 * win.u
                            fill: modelData.now ? Qt.tint(Theme.bg, Qt.rgba(1, 1, 1, 0.1)) : "transparent"
                            run: () => win.doAction(modelData.k || modelData.key)
                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                x: 14 * win.u
                                spacing: 16 * win.u
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 22 * win.u
                                    textFormat: Text.PlainText
                                    text: modelData.now ? CartStyle.gPlay : String(modelData.n || index + 1)
                                    color: modelData.now ? Theme.accent : win.faint
                                    font.family: modelData.now ? CartStyle.glyphs : CartStyle.face
                                    font.pixelSize: Math.round(15 * win.u)
                                }
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 330 * win.u
                                    Text {
                                        width: parent.width; textFormat: Text.PlainText; text: modelData.title; elide: Text.ElideRight
                                        color: Theme.fg
                                        font.family: CartStyle.face; font.pixelSize: Math.round(19 * win.u); font.weight: Font.Light
                                    }
                                    Text {
                                        width: parent.width; textFormat: Text.PlainText; text: modelData.sub; elide: Text.ElideRight
                                        visible: text !== ""
                                        color: win.dim
                                        font.family: CartStyle.face; font.pixelSize: Math.round(14 * win.u)
                                    }
                                }
                            }
                        }
                    }
                    Text {
                        visible: mp.rows.length === 0
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: Cart.localMode ? "No music in your Music folder." : Media.hasPlayer ? "This player keeps no queue to show." : "Nothing waits to be played."
                        color: win.faint
                        font.family: CartStyle.face; font.pixelSize: Math.round(19 * win.u); font.weight: Font.Light
                    }
                }
            }
        }
    }

    // ---- video and pictures: the newest files of your folders, opened in their own programs
    Component {
        id: videoPage
        Flickable {
            id: vp
            interactive: false
            readonly property real cw: 300 * win.u
            readonly property real ch: 196 * win.u
            readonly property real gap: 12 * win.u
            contentWidth: win.margin * 2 + 260 * win.u + gap + Math.ceil(Cart.videos.length / 2) * (cw + gap)
            Behavior on contentX { NumberAnimation { duration: win.anim; easing.type: Easing.OutCubic } }
            Item {
                x: win.margin
                width: vp.contentWidth; height: vp.height
                CartTile {
                    tileKey: "video:seans"
                    u: win.u; focused: Cart.focusKey === tileKey
                    width: 260 * win.u; height: vp.ch * 2 + vp.gap
                    lit: Cinema.active
                    kicker: "SEANS"
                    glyph: CartStyle.gMovie
                    label: Cinema.active ? "cinema mode is on" : "cinema mode"
                    sub: Cinema.active ? "A turns it off" : "notifications off, the screen stays awake"
                    run: () => Cinema.toggle()
                }
                Repeater {
                    model: Cart.videos
                    CartTile {
                        required property var modelData
                        required property int index
                        tileKey: "video:" + modelData.path
                        u: win.u; focused: Cart.focusKey === tileKey
                        x: 260 * win.u + vp.gap + Math.floor(index / 2) * (vp.cw + vp.gap)
                        y: (index % 2) * (vp.ch + vp.gap)
                        width: vp.cw; height: vp.ch
                        glyph: CartStyle.gVideo
                        art: modelData.thumb || ""
                        label: modelData.name
                        labelSize: 22 * win.u
                        sub: Qt.formatDate(new Date(modelData.when * 1000), "d MMM yyyy")
                        run: () => Cart.view("video", index)
                    }
                }
                Text {
                    visible: Cart.videos.length === 0
                    x: 300 * win.u; y: 40 * win.u
                    width: 700 * win.u; wrapMode: Text.Wrap
                    text: "No videos in your Videos folder."
                    color: win.dim
                    font.family: CartStyle.face; font.pixelSize: Math.round(30 * win.u); font.weight: Font.Light
                }
            }
        }
    }
    Component {
        id: picturesPage
        Flickable {
            id: pp
            interactive: false
            readonly property real cs: 254 * win.u
            readonly property real gap: 12 * win.u
            contentWidth: win.margin * 2 + Math.ceil(Cart.pictures.length / 2) * (cs + gap)
            Behavior on contentX { NumberAnimation { duration: win.anim; easing.type: Easing.OutCubic } }
            Item {
                x: win.margin
                width: pp.contentWidth; height: pp.height
                Repeater {
                    model: Cart.pictures
                    CartTile {
                        required property var modelData
                        required property int index
                        tileKey: "picture:" + modelData.path
                        u: win.u; focused: Cart.focusKey === tileKey
                        x: Math.floor(index / 2) * (pp.cs + pp.gap)
                        y: (index % 2) * (pp.cs + pp.gap)
                        width: pp.cs; height: pp.cs
                        art: modelData.path
                        artOnly: true
                        glyph: CartStyle.gPicture
                        label: modelData.name
                        sub: Qt.formatDate(new Date(modelData.when * 1000), "d MMMM yyyy")
                        run: () => Cart.view("picture", index)
                    }
                }
                Text {
                    visible: Cart.pictures.length === 0
                    y: 40 * win.u
                    width: 700 * win.u; wrapMode: Text.Wrap
                    text: "No pictures in your Pictures folder."
                    color: win.dim
                    font.family: CartStyle.face; font.pixelSize: Math.round(30 * win.u); font.weight: Font.Light
                }
            }
        }
    }

    // ---- apps: the ones you use most first
    Component {
        id: appsPage
        Flickable {
            id: ap
            interactive: false
            readonly property real cs: 200 * win.u
            readonly property real gap: 12 * win.u
            readonly property var apps: (DesktopEntries.applications.values || [])
                .filter(e => e && e.id && !e.noDisplay)
                .map(e => ({ id: String(e.id), name: String(e.name || e.id), icon: String(e.icon || ""), score: Usage.score("app:" + String(e.name || e.id)) }))
                .sort((a, b) => (b.score - a.score) || a.name.localeCompare(b.name))
                .slice(0, 60)
            contentWidth: win.margin * 2 + Math.ceil(apps.length / 2) * (cs + gap)
            Behavior on contentX { NumberAnimation { duration: win.anim; easing.type: Easing.OutCubic } }
            Item {
                x: win.margin
                width: ap.contentWidth; height: ap.height
                Repeater {
                    model: ap.apps
                    CartTile {
                        required property var modelData
                        required property int index
                        tileKey: "app:" + modelData.id
                        u: win.u; focused: Cart.focusKey === tileKey
                        x: Math.floor(index / 2) * (ap.cs + ap.gap)
                        y: (index % 2) * (ap.cs + ap.gap)
                        width: ap.cs; height: ap.cs
                        label: modelData.name
                        labelSize: 20 * win.u
                        run: () => {
                            const e = DesktopEntries.byId(modelData.id)
                            if (e) { AppStart.run(e); Usage.bump("app:" + modelData.name); Cart.close() }
                        }
                        AppIcon {
                            x: 22 * win.u; y: 22 * win.u
                            width: 72 * win.u; height: 72 * win.u
                            source: Icons.resolve(modelData.icon, modelData.id)
                            fallbackText: modelData.name
                        }
                    }
                }
            }
        }
    }

    // ---- settings: the few a couch needs
    Component {
        id: settingsPage
        Flickable {
            id: sp
            interactive: false
            readonly property real cw: 268 * win.u
            readonly property real ch: 204 * win.u
            readonly property real gap: 12 * win.u
            readonly property var items: [
                { k: "set:game", kicker: "GAME", g: CartStyle.gGamepad, lit: Game.active, label: Game.active ? "game mode is on" : "game mode",
                  sub: "effects off, performance profile" },
                { k: "set:seans", kicker: "SEANS", g: CartStyle.gMovie, lit: Cinema.active, label: Cinema.active ? "cinema mode is on" : "cinema mode",
                  sub: "notifications off, no sleep" },
                { k: "set:dnd", kicker: "QUIET", g: CartStyle.gBell, lit: Notifs.dnd, label: Notifs.dnd ? "do not disturb is on" : "do not disturb",
                  sub: "notifications wait" },
                { k: "set:mute", kicker: "VOLUME", g: CartStyle.gMute, lit: Audio.muted, label: Audio.muted ? "muted" : "mute",
                  sub: Audio.ready ? "the default output" : "no output" },
                { k: "set:volup", kicker: "VOLUME", g: CartStyle.gVolUp, lit: false, label: "louder", sub: Math.round(Audio.volume * 100) + "%" },
                { k: "set:voldown", kicker: "VOLUME", g: CartStyle.gVolDown, lit: false, label: "quieter", sub: Math.round(Audio.volume * 100) + "%" },
                { k: "set:gamescope", kicker: "GAMESCOPE", g: CartStyle.gGamepad, lit: Config.cartGamescope,
                  label: Config.cartGamescope ? "games in gamescope" : "games as they are", sub: "full screen, scaling, a frame limit" },
                { k: "set:menu", kicker: "QUICK MENU", g: CartStyle.gTune, lit: false, label: "volume, sleep",
                  sub: Cart.padWake === "enabled" ? "the pad may wake the machine" : Cart.padWake === "disabled" ? "the pad cannot wake the machine" : "Select on the pad, or M" },
                { k: "set:tuner", kicker: "TUNER", g: CartStyle.gTune, lit: false, label: "all the settings", sub: "on the desktop" },
                { k: "set:leave", kicker: "DESKTOP", g: CartStyle.gDesktop, lit: false, label: "leave CART", sub: Cart.pad !== "" ? "controller: " + Cart.pad : Cart.padMissing ? "keys only: python-evdev is missing" : "no controller plugged in" }

            ].concat(Cart.padWake === "disabled" || Cart.padWake === "blocked" ? [
                // ROADMAP 187: the pad's port may not wake the machine; A says how (a root udev rule, the installer's)
                { k: "set:wake", kicker: "WAKE", g: CartStyle.gGamepad, lit: false,
                  label: Cart.padWake === "blocked" ? "the USB controller may not wake" : "the pad cannot wake the machine",
                  sub: "A: how to allow it (install.sh --pad-wake)" }] : [])
            contentWidth: win.margin * 2 + Math.ceil(items.length / 2) * (cw + gap)
            Behavior on contentX { NumberAnimation { duration: win.anim; easing.type: Easing.OutCubic } }
            Item {
                x: win.margin
                width: sp.contentWidth; height: sp.height
                Repeater {
                    model: sp.items
                    CartTile {
                        required property var modelData
                        required property int index
                        tileKey: modelData.k
                        u: win.u; focused: Cart.focusKey === tileKey
                        x: Math.floor(index / 2) * (sp.cw + sp.gap)
                        y: (index % 2) * (sp.ch + sp.gap)
                        width: sp.cw; height: sp.ch
                        kicker: modelData.kicker
                        glyph: modelData.g
                        lit: modelData.lit
                        label: modelData.label
                        sub: modelData.sub
                        labelSize: 26 * win.u
                        run: () => win.doAction(modelData.k || modelData.key)
                    }
                }
            }
        }
    }

    // ---- the search's hits (Open work 7.7): what you typed on top, the hits as tiles under it, games, then
    // applications, then files; one row while the keyboard is up, two when it is not
    Component {
        id: searchPage
        Flickable {
            id: sr
            interactive: false
            readonly property int lines: Cart.typing ? 1 : 2
            readonly property real cw: 236 * win.u
            readonly property real ch: Cart.typing ? 110 * win.u : 186 * win.u
            readonly property real gap: 12 * win.u
            contentWidth: win.margin * 2 + Math.ceil(Cart.results.length / lines) * (cw + gap)
            Behavior on contentX { NumberAnimation { duration: win.anim; easing.type: Easing.OutCubic } }
            Item {
                width: sr.contentWidth; height: sr.height
                // the words, with a caret while the keyboard has the focus
                Item {
                    x: win.margin + sr.contentX
                    width: win.width - 2 * win.margin; height: 84 * win.u
                    Rectangle {
                        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                        height: Math.max(2, 3 * win.u)
                        color: Cart.typing ? Theme.accent : win.faint
                    }
                    Text {
                        id: words
                        anchors { left: parent.left; bottom: parent.bottom; bottomMargin: 12 * win.u }
                        textFormat: Text.PlainText
                        text: Cart.query !== "" ? Cart.query : "games, applications, files"
                        color: Cart.query !== "" ? Theme.fg : win.faint
                        font.family: CartStyle.face; font.pixelSize: Math.round(48 * win.u); font.weight: Font.Light
                    }
                    Rectangle {
                        visible: Cart.typing && Cart.query !== ""
                        x: words.x + words.width + 4 * win.u
                        anchors.bottom: words.bottom
                        width: Math.max(2, 3 * win.u); height: 46 * win.u
                        color: Theme.fg
                        SequentialAnimation on opacity { loops: Animation.Infinite; running: Cart.typing; NumberAnimation { to: 0; duration: 500 } NumberAnimation { to: 1; duration: 500 } }
                    }
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 16 * win.u }
                        textFormat: Text.PlainText
                        text: Cart.query.trim() === "" ? "" : Cart.results.length === 0 ? "nothing found"
                            : [[Cart.gameHits.length, "game"], [Cart.appHits.length, "application"], [Cart.fileHits.length, "file"]]
                                .map(c => c[0] + " " + c[1] + (c[0] === 1 ? "" : "s")).join(" \u00b7 ")
                        color: win.dim
                        font.family: CartStyle.face; font.pixelSize: Math.round(17 * win.u)
                    }
                }
                Repeater {
                    model: Cart.results
                    CartTile {
                        required property var modelData
                        required property int index
                        tileKey: modelData.key
                        u: win.u; focused: !Cart.typing && Cart.focusKey === tileKey
                        x: win.margin + Math.floor(index / sr.lines) * (sr.cw + sr.gap)
                        y: 112 * win.u + (index % sr.lines) * (sr.ch + sr.gap)
                        width: sr.cw; height: sr.ch
                        kicker: ({ game: "GAME", app: "APPLICATION", picture: "PICTURE", video: "VIDEO", music: "MUSIC", file: "FILE" })[modelData.kind] || ""
                        art: modelData.kind === "app" ? "" : (modelData.art || "")
                        label: modelData.name
                        labelSize: 20 * win.u
                        sub: modelData.sub || ""
                        glyph: Cart.typing ? "" : modelData.kind === "game" ? CartStyle.gGamepad : modelData.kind === "picture" ? CartStyle.gPicture
                             : modelData.kind === "video" ? CartStyle.gVideo : modelData.kind === "music" ? CartStyle.gMusic
                             : modelData.kind === "app" ? "" : CartStyle.gDownload
                        lit: modelData.kind === "game" && index === 0
                        run: () => Cart.openHit(modelData)
                        AppIcon {
                            visible: modelData.kind === "app"
                            anchors { right: parent.right; top: parent.top; margins: (Cart.typing ? 10 : 16) * win.u }
                            width: (Cart.typing ? 30 : 52) * win.u; height: width
                            source: visible ? Icons.resolve(modelData.icon, modelData.id) : ""
                            fallbackText: modelData.name
                        }
                    }
                }
            }
        }
    }

    // the keyboard on screen, under the hits while the search has it
    CartKeyboard {
        id: osk
        visible: Cart.searching && Cart.typing && !Cart.viewing
        active: visible && Cart.side === ""
        u: win.u
        x: win.margin
        width: Math.min(1100 * win.u, win.width - 2 * win.margin)
        height: implicitHeight
        y: win.height - 96 * win.u - height
        z: 50
        onTyped: t => win.typeText(t)
        onErase: win.eraseText()
        onDone: win.searchDone()
        onLeaveUp: if (Cart.results.length) win.searchDone()
    }

    // a line that says why something happened (gamescope missing, the game started without it)
    Text {
        x: win.margin
        anchors { bottom: parent.bottom; bottomMargin: 86 * win.u }
        width: win.width - 2 * win.margin
        visible: Cart.hint !== ""
        textFormat: Text.PlainText
        text: Cart.hint
        wrapMode: Text.Wrap
        color: Theme.accent
        z: 60
        font.family: CartStyle.face; font.pixelSize: Math.round(19 * win.u)
    }

    // a video or a picture, full screen inside CART (Cart.view)
    CartViewer { id: viewer; anchors.fill: parent; u: win.u; z: 100 }

    // the menu at the side, over everything (also over a video)
    Rectangle {
        anchors.fill: parent
        z: 190
        visible: Cart.side !== ""
        color: Qt.rgba(0, 0, 0, 0.45)
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: Cart.closeSide() }
    }
    CartSide {
        z: 200
        visible: Cart.side !== ""
        u: win.u
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
        kicker: Cart.side === "quick" ? "QUICK MENU" : Cart.side === "game" ? "GAMESCOPE" : Cart.side === "sleep" ? "SLEEP" : ""
        title: Cart.side === "quick" ? "CART" : Cart.side === "game" ? (win.sideGameItem ? win.sideGameItem.name : "this game")
             : Cart.side === "sleep" ? "go to sleep?" : ""
        rows: win.sideRows
        current: Cart.sideRow
        onPick: i => win.sidePick(i)
        onChange: (i, by) => { Cart.sideRow = i; win.sideChange(i, by) }
    }
}
