// CartScreen.qml — CART's window (services/Cart.qml): the whole screen, on the overlay layer, taking the keyboard.
//
//   pivots   home · games · music · video · pictures · apps · settings, in large thin words along the top; the one you
//            are on is bright, the rest dim and run off the edge. Q / E, Tab, Page Up / Down or the shoulder buttons
//            change pivot; walking off the left or right end of a page does too.
//   tiles    flat blocks under the pivots, walked by where they stand (arrows or the D-pad), opened with Enter / A.
//   back     Esc, Backspace or B: to home, and from home back to the desktop. F10, Menu or the guide button leave at once.
//   X        play / pause wherever you are; the music pivot is the now-playing screen with the queue beside it.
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
    WlrLayershell.namespace: "revish-cart"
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
        if (!cur) { ensureFocus(); return }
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
        if (best) { Cart.focusKey = best.tileKey; reveal(); return }
        if (dir === "right") Cart.step(1)
        else if (dir === "left") Cart.step(-1)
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
        if (Cart.viewing) { viewer.act(word); return }          // a video or a picture in front takes every word
        switch (word) {
        case "up": case "down": case "left": case "right": move(word); break
        case "accept": accept(); break
        case "back": back(); break
        case "next": Cart.step(1); break
        case "prev": Cart.step(-1); break
        case "x": if (Cart.localMode) Cart.localToggle(); else Media.toggle(); break
        case "y": Cart.refresh(); break
        case "home": Cart.setPivot(0); break
        case "menu": case "leave": Cart.close(); break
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
    }
    Connections { target: Media; function onHasPlayerChanged() { Qt.callLater(win.ensureFocus) } }

    Item {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            const k = ev.key
            const shift = ev.modifiers & Qt.ShiftModifier
            if (k === Qt.Key_Left) win.act("left")
            else if (k === Qt.Key_Right) win.act("right")
            else if (k === Qt.Key_Up) win.act("up")
            else if (k === Qt.Key_Down) win.act("down")
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) win.act("accept")
            else if (k === Qt.Key_Escape || k === Qt.Key_Backspace) win.act("back")
            else if (k === Qt.Key_Backtab || (k === Qt.Key_Tab && shift) || k === Qt.Key_PageUp || k === Qt.Key_Q) win.act("prev")
            else if (k === Qt.Key_Tab || k === Qt.Key_PageDown || k === Qt.Key_E) win.act("next")
            else if (k === Qt.Key_X || k === Qt.Key_P || k === Qt.Key_MediaTogglePlayPause) win.act("x")
            else if (k === Qt.Key_Y) win.act("y")
            else if (k === Qt.Key_Home) win.act("home")
            else if (k === Qt.Key_F10 || k === Qt.Key_Menu) win.act("leave")
            else if (k === Qt.Key_MediaNext) Media.next()
            else if (k === Qt.Key_MediaPrevious) Media.previous()
            else return
            ev.accepted = true
        }
    }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.RightButton; onClicked: win.act("back") }

    // ---------------------------------------------------------------- the ground: the pivot's name, huge and faint
    Text {
        x: win.width - width + 30 * win.u
        y: win.height - height * 0.86
        text: Cart.pivotName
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
            text: Cart.pad !== "" ? CartStyle.gGamepad : ""
            visible: text !== ""
            color: win.dim
            font.family: CartStyle.glyphs
            font.pixelSize: Math.round(24 * win.u)
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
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
        Row {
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
        sourceComponent: [homePage, gamesPage, musicPage, videoPage, picturesPage, appsPage, settingsPage][Cart.pivot]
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
        visible: !!tile && tile.artOnly
        Text {
            width: parent.width
            text: parent.tile ? parent.tile.label : ""
            color: Theme.fg
            elide: Text.ElideRight
            font.family: CartStyle.face
            font.pixelSize: Math.round(30 * win.u)
            font.weight: Font.Light
        }
        Text {
            width: parent.width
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
                return [
                    { k: pad ? "A" : "Enter", t: "open" },
                    { k: pad ? "B" : "Esc", t: Cart.pivot === 0 ? "desktop" : "home" },
                    { k: pad ? "LB  RB" : "Q  E", t: "pivots" },
                    { k: "X", t: Media.playing ? "pause" : "play" },
                    { k: "Y", t: "refresh" }
                ].concat([{ k: pad ? "\u2261" : "F10", t: "leave" }])
            }
            Row {
                required property var modelData
                spacing: 10 * win.u
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(height, keyText.implicitWidth + 16 * win.u)
                    height: 30 * win.u
                    radius: Cart.pad !== "" ? height / 2 : 4 * win.u
                    color: "transparent"
                    border.width: Math.max(1, 1.5 * win.u)
                    border.color: win.dim
                    Text {
                        id: keyText
                        anchors.centerIn: parent
                        text: modelData.k
                        color: Theme.fg
                        font.family: CartStyle.face
                        font.pixelSize: Math.round(13 * win.u)
                        font.weight: Font.DemiBold
                    }
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.t
                    color: win.dim
                    font.family: CartStyle.face
                    font.pixelSize: Math.round(17 * win.u)
                    font.weight: Font.Light
                }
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
                                width: parent.width
                                text: Cart.localTrack ? Cart.localTrack.name : Media.hasTrack ? (Media.title || "untitled") : Cart.music.length ? "your music" : "nothing is playing"
                                color: Theme.fg; elide: Text.ElideRight
                                font.family: CartStyle.face; font.pixelSize: Math.round(19 * win.u); font.weight: Font.Light
                            }
                            Text {
                                width: parent.width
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
                        sub: win.ago(modelData.last)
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
                        width: parent.width
                        text: Cart.localMode ? (Cart.localTrack ? Cart.localTrack.name : (Cart.music.length ? Cart.music.length + " tracks" : "no music found"))
                            : Media.hasTrack ? (Media.title || "untitled") : "start a player"
                        color: Theme.fg
                        wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                        font.family: CartStyle.face; font.pixelSize: Math.round(54 * win.u); font.weight: Font.Light
                        lineHeight: 1.02
                    }
                    Text {
                        width: parent.width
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
                        Text { text: Cart.localMode ? Media.fmtTime(Cart.localPos / 1000) : Media.fmtTime(Media.pos); color: win.dim; font.family: CartStyle.face; font.pixelSize: Math.round(15 * win.u) }
                        Text { anchors.right: parent.right; text: Cart.localMode ? Media.fmtTime(Cart.localLen / 1000) : Media.fmtTime(Media.len); color: win.dim; font.family: CartStyle.face; font.pixelSize: Math.round(15 * win.u) }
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
                                    text: modelData.now ? CartStyle.gPlay : String(modelData.n || index + 1)
                                    color: modelData.now ? Theme.accent : win.faint
                                    font.family: modelData.now ? CartStyle.glyphs : CartStyle.face
                                    font.pixelSize: Math.round(15 * win.u)
                                }
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 330 * win.u
                                    Text {
                                        width: parent.width; text: modelData.title; elide: Text.ElideRight
                                        color: Theme.fg
                                        font.family: CartStyle.face; font.pixelSize: Math.round(19 * win.u); font.weight: Font.Light
                                    }
                                    Text {
                                        width: parent.width; text: modelData.sub; elide: Text.ElideRight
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
                            if (e) { e.execute(); Usage.bump("app:" + modelData.name); Cart.close() }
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
                { k: "set:tuner", kicker: "TUNER", g: CartStyle.gTune, lit: false, label: "all the settings", sub: "on the desktop" },
                { k: "set:leave", kicker: "DESKTOP", g: CartStyle.gDesktop, lit: false, label: "leave CART", sub: Cart.pad !== "" ? "controller: " + Cart.pad : Cart.padMissing ? "keys only: python-evdev is missing" : "no controller plugged in" }

            ]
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

    // a video or a picture, full screen inside CART (Cart.view)
    CartViewer { id: viewer; anchors.fill: parent; u: win.u; z: 100 }
}
