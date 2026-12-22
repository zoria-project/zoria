// Burrow.qml — under the desktop: a room for each day, joined by a tunnel, with what the day left in it. The rabbit is in
// today's; beside it, what it would like and what you can do. Opened by clicking the rabbit (DesktopHare.qml). Left alone it
// goes about: looks at old things, carries what you gave it to its nest and sleeps there. A click on a room calls it there; it can be stroked, fetches its
// ball (HareBall.qml), and hides in one of the rooms for you to find.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.components
import qs.services
import "burrow.js" as Life
import "hareShape.js" as Shape

PanelWindow {
    id: root
    required property var pet
    required property real now
    property int pixel: 3
    property bool leftSide: false
    property int bottomGap: 0
    property var worn: ({ head: "nothing", body: "nothing" })
    signal acted(string action)
    signal delivered(var errand)
    signal named(string name)
    signal moveRequested()
    signal hideRequested()
    signal dismissed()
    readonly property string today: Life.day(now)
    readonly property string petName: Config.hareName.trim()
    readonly property bool asleep: Life.phase(pet, now) === "asleep"
    readonly property color earth: "#0e0c0b"
    readonly property color wall: "#8b8174"
    readonly property color cream: "#f3e9d2"
    readonly property color dim: "#a39a8d"
    readonly property int deep: 300                    // the earth's height, without the way in above it
    readonly property int sky: 26
    property bool naming: petName === "" && pet.bond === 0 && pet.rooms.length < 2      // asked once, the first day
    property int hintRoom: -1                          // the thing under the pointer: which room, and what it is
    property string hint: ""
    property string gave: "carrot"
    property bool wardrobe: false
    readonly property int where: rabbit.room           // which room it is in, counted from today's: 0
    readonly property string carried: rabbit.errand && rabbit.holds ? rabbit.errand.thing : ""
    readonly property int first: 300                   // how wide today's room is with its earth, and an older one
    readonly property int other: 230
    readonly property int nest: pet.rooms.length - 1 - pet.rooms.findIndex(r => r.n === pet.nest)      // past the last: none

    // hide and seek, in the rooms you can see
    readonly property int last: Math.min(pet.rooms.length - 1, 3, Math.max(0, Math.floor((width - 400 - first) / other - .35)))
    property int hidden: -1                            // the room it is hiding in; -1: it is not
    property var tried: []
    property string word: ""
    function ballAt() { const p = ball.mapToItem(null, 7, 7); return [Math.round(p.x), Math.round(p.y)] }      // on the surface (tests)
    Timer { id: hush; interval: 3500; onTriggered: root.word = "" }
    function tell(w) { word = w; hush.restart() }
    function hide() {
        if (hidden >= 0) { found(false); return }
        if (asleep || last < 1 || digsIn.running) return
        rabbit.wants = ""; rabbit.drop()
        ball.rest()
        tried = []
        rabbit.play("dig")
        digsIn.restart()
    }
    Timer { id: digsIn; interval: Config.reducedMotion ? 300 : 1300; onTriggered: { root.hidden = Math.floor(Math.random() * (root.last + 1)); rabbit.under(root.hidden) } }
    function lookIn(i) {
        if (i > last || tried.indexOf(i) >= 0) return
        if (i === hidden) { found(true); return }
        tried = tried.concat([i])
        tell("not in there")
    }
    function found(byYou) {
        hidden = -1
        rabbit.buried = 0
        rabbit.play("greet")
        tell(byYou ? "you found it" : "here it is")
        if (byYou) acted("found")
    }

    function react(action) { if (hidden >= 0) found(false); rabbit.wants = action; rabbit.home() }
    function roomAt(i) { return pet.rooms[pet.rooms.length - 1 - i] }
    function middle(i) { return (leftSide ? 1 : -1) * (i === 0 ? first / 2 : first + (i - .5) * other) }      // across the list
    function centre(i) { return i === 0 ? sky + 140 : sky + [112, 176, 108, 170][((roomAt(i) ? roomAt(i).n : 0) % 4 + 4) % 4] }
    function floorAt(i) { return centre(i) + (i === 0 ? 82 : 52) }

    anchors { left: true; right: true; bottom: true }
    margins.bottom: bottomGap
    implicitHeight: deep + sky
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    mask: Region { item: land }
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.namespace: "zoria-burrow"
    WlrLayershell.keyboardFocus: naming ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.OnDemand      // the keys are its own only while you write its name

    component Word: Txt { color: root.cream; font.pixelSize: 13 }
    component Act: Word {
        id: act
        signal clicked()
        color: !enabled ? "#5d564d" : area.containsMouse || activeFocus ? "#ffffff" : root.cream
        font.bold: true
        font.underline: activeFocus
        activeFocusOnTab: true
        height: 24
        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed: clicked()
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: clicked()
        MouseArea { id: area; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: act.clicked() }
    }

    Item { id: land; y: root.sky; width: parent.width; height: root.deep }      // where clicks land: it stays put while the earth slides in
    FocusScope {
        id: body
        width: parent.width
        height: parent.height
        focus: true
        Keys.onEscapePressed: root.dismissed()
        y: Config.reducedMotion || up ? 0 : height
        property bool up: false
        Component.onCompleted: up = true
        Behavior on y { enabled: !Config.reducedMotion; NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }

        Rectangle {                                    // the earth, under a line of ground
            id: ground
            y: root.sky
            width: parent.width
            height: root.deep
            color: root.earth
            Canvas {
                anchors.fill: parent
                onWidthChanged: requestPaint()
                onPaint: {
                    const c = getContext("2d")
                    c.reset()
                    let r = 99
                    const next = () => (r = (r * 16807) % 2147483647) / 2147483647
                    for (let i = 0; i < width / 3.4; i++) { c.fillStyle = next() > .5 ? "#1a1716" : "#221e1c"; c.fillRect(Math.round(next() * width), Math.round(8 + next() * (height - 12)), 4, 2) }
                }
            }
            Rectangle { width: parent.width; height: 2; color: "#d4d4d4" }
        }

        ListView {
            id: rooms
            anchors.fill: parent
            orientation: ListView.Horizontal
            layoutDirection: root.leftSide ? Qt.LeftToRight : Qt.RightToLeft      // today is by the side it comes out on
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            model: root.pet.rooms.length
            interactive: contentWidth > width
            Component.onCompleted: rabbit.parent = contentItem
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: ev => {
                    const d = (ev.angleDelta.y || ev.angleDelta.x) * (root.leftSide ? -1 : 1)
                    rooms.contentX = Math.max(rooms.originX, Math.min(rooms.originX + rooms.contentWidth - rooms.width, rooms.contentX - d))
                }
            }

            // beside today's room: a name to give, or what it would like
            header: Item {
                width: 400
                height: rooms.height
                Canvas {                               // where tomorrow's room will be
                    anchors.fill: parent
                    opacity: 0.6
                    onPaint: {
                        const c = getContext("2d")
                        c.reset()
                        c.strokeStyle = "#4a443d"
                        c.setLineDash([3, 5])
                        c.beginPath()
                        c.ellipse(width - (root.leftSide ? width - 20 : 160), root.sky + 226, 132, 44)
                        c.stroke()
                    }
                }
                Column {                               // what it wears
                    visible: root.wardrobe
                    x: 24
                    y: root.sky + 26
                    width: parent.width - 48
                    spacing: 5
                    Word { font.pixelSize: 16; font.bold: true; text: "Wardrobe" }
                    Word { color: root.wall; font.pixelSize: 12; font.bold: true; text: "HEAD" }
                    HareRack { width: parent.width; pieces: Shape.HEADWEAR; key: "hareHead"; worn: Config.hareHead }
                    Word { color: root.wall; font.pixelSize: 12; font.bold: true; text: "BACK" }
                    HareRack { width: parent.width; pieces: Shape.BODYWEAR; key: "hareBody"; worn: Config.hareBody }
                    Row {                              // the dye of its wool and cloth
                        spacing: 9
                        height: 24
                        Word { color: root.wall; font.pixelSize: 12; font.bold: true; text: "COLOUR"; rightPadding: 6 }
                        Repeater {
                            model: Object.keys(Shape.DYES)
                            Rectangle {
                                id: pot
                                required property string modelData
                                readonly property bool on: Config.hareDye === modelData
                                function pick() { Settings.setConfig("hareDye", modelData) }
                                width: 18; height: 18; radius: 9
                                color: Shape.DYES[modelData][0]
                                border.width: on || activeFocus ? 2 : 1
                                border.color: on ? "#ffffff" : activeFocus ? root.cream : root.wall
                                activeFocusOnTab: true
                                Keys.onReturnPressed: pick()
                                Keys.onSpacePressed: pick()
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: modelData === "own" ? "as sewn" : modelData
                                Accessible.checked: on
                                Accessible.onPressAction: pick()
                                Rectangle { visible: pot.modelData === "own"; x: 9; y: 2; width: 7; height: 14; radius: 3; color: Shape.DYES.own[3] }      // two colours: each as it was sewn
                                MouseArea { anchors.fill: parent; anchors.margins: -3; cursorShape: Qt.PointingHandCursor; onClicked: pot.pick() }
                            }
                        }
                    }
                    Act {
                        text: (Config.hareDresses ? "■" : "□") + "  let it dress itself"
                        font.bold: false
                        Accessible.role: Accessible.CheckBox
                        Accessible.checked: Config.hareDresses
                        onClicked: Settings.setConfig("hareDresses", !Config.hareDresses)
                    }
                }
                Column {
                    visible: !root.wardrobe
                    x: 24
                    y: root.sky + 30
                    width: parent.width - 48
                    spacing: 5
                    Word { visible: !root.naming; width: parent.width; elide: Text.ElideRight; font.pixelSize: 16; font.bold: true; text: root.petName || "No name yet" }
                    Word { visible: !root.naming; color: root.dim; text: "day " + Life.days(root.pet, root.now) + (Life.found(root.pet) ? "  ·  " + Life.found(root.pet) : "") }
                    Word { visible: !root.naming; text: root.word !== "" ? root.word : root.hidden >= 0 ? "is hiding. Which room?" : Life.says(root.pet, root.now) }
                    Word { visible: root.naming; font.pixelSize: 16; font.bold: true; text: "What is it called?" }
                    Rectangle {
                        visible: root.naming
                        width: 260
                        height: 32
                        color: "#050505"
                        border.color: field.activeFocus ? root.cream : root.wall
                        TextInput {
                            id: field
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true
                            color: root.cream
                            selectionColor: root.wall
                            font.family: Theme.font
                            font.pixelSize: 14
                            maximumLength: 24
                            selectByMouse: true
                            text: root.petName
                            Accessible.name: "The rabbit's name"
                            function take() { if (visible) forceActiveFocus() }
                            onVisibleChanged: if (visible) { text = root.petName; take() }
                            Component.onCompleted: Qt.callLater(take)       // once it is in the window
                            onAccepted: { root.named(text.trim()); root.naming = false }
                            Keys.onEscapePressed: root.naming = false
                        }
                    }
                    Row {
                        visible: root.naming
                        spacing: 22
                        Act { text: "KEEP IT"; onClicked: field.accepted() }
                        Act { text: root.petName === "" ? "NO NAME" : "CANCEL"; onClicked: root.naming = false }
                    }
                    Item { visible: !root.naming; width: 1; height: 4 }
                    Row {
                        visible: !root.naming
                        spacing: 22
                        Act { visible: root.asleep; text: "WAKE IT"; onClicked: root.acted("wake") }
                        Act { visible: !root.asleep; text: "GIVE"; Accessible.description: Life.THINGS[Life.gift(root.pet)].name; onClicked: root.acted("give") }
                        Act { visible: !root.asleep; text: "PLAY"; onClicked: root.acted("play") }
                        Act { visible: !root.asleep && root.last > 0; text: root.hidden >= 0 ? "GIVE UP" : "HIDE"; Accessible.description: "Hide and seek, in the rooms you see"; onClicked: root.hide() }
                        Act { visible: !root.asleep && root.pet.wish >= 0; text: "LEAVE IT"; onClicked: root.acted("leave") }
                    }
                }
                Row {
                    x: 24
                    y: parent.height - 34
                    spacing: 16
                    visible: !root.wardrobe
                    Act { text: root.petName === "" ? "name it" : "rename"; visible: !root.naming; font.bold: false; font.pixelSize: 12; onClicked: root.naming = true }
                    Act { text: "wardrobe"; visible: !root.naming; font.bold: false; font.pixelSize: 12; onClicked: root.wardrobe = true }
                    Act { text: "other side"; font.bold: false; font.pixelSize: 12; onClicked: root.moveRequested() }
                    Act { text: "hide the rabbit"; font.bold: false; font.pixelSize: 12; onClicked: root.hideRequested() }
                }
                Act { x: 24; y: parent.height - 34; visible: root.wardrobe; text: "done"; font.pixelSize: 12; onClicked: root.wardrobe = false }
                Act { x: parent.width - 34; y: root.sky + 10; text: "×"; font.pixelSize: 20; Accessible.name: "Close the burrow"; onClicked: root.dismissed() }
            }

            delegate: Item {
                id: room
                required property int index
                readonly property var it: root.pet.rooms[root.pet.rooms.length - 1 - index] || ({ n: 0, day: root.today, finds: [], away: 0 })
                readonly property bool now: index === 0
                readonly property bool last: index === root.pet.rooms.length - 1
                readonly property bool nest: index === root.nest
                readonly property real rx: now ? 128 : nest ? 96 : 84
                readonly property real ry: now ? 82 : 52
                readonly property real cx: width / 2
                readonly property real cy: root.centre(index)
                width: now ? root.first : root.other
                height: rooms.height
                Canvas {
                    id: dug
                    anchors.fill: parent
                    onPaint: {
                        const c = getContext("2d")
                        c.reset()
                        const side = root.leftSide ? 1 : -1                              // older rooms lie this way
                        // a tunnel runs from floor to floor, the same curve in both rooms, each drawing its half
                        function way(i) {
                            const far = root.middle(i) - root.middle(room.index), a = room.cy + room.ry - 30, b = root.floorAt(i) - 30
                            c.beginPath()
                            c.moveTo(room.cx, a)
                            c.bezierCurveTo(room.cx + far / 2, a, room.cx + far / 2, b, room.cx + far, b)
                            c.stroke()
                        }
                        for (const layer of [[4, "#8b8174"], [0, "#030303"]]) {
                            c.strokeStyle = c.fillStyle = layer[1]
                            c.lineWidth = 50 + layer[0]
                            if (!room.last) way(room.index + 1)
                            if (!room.now) way(room.index - 1)
                            else {                                 // the way in, from the ground above
                                c.lineWidth = 34 + layer[0]
                                c.beginPath()
                                c.moveTo(room.cx + side * 112, layer[0] ? root.sky : root.sky - 16)
                                c.bezierCurveTo(room.cx + side * 118, root.sky + 40, room.cx + side * 84, root.sky + 50, room.cx + side * 60, room.cy - 20)
                                c.stroke()
                            }
                            const x = room.rx + layer[0] / 2, y = room.ry + layer[0] / 2
                            c.beginPath()
                            c.ellipse(room.cx - x, room.cy - y, 2 * x, 2 * y)
                            c.fill()
                        }
                    }
                    Connections { target: root; function onLeftSideChanged() { dug.requestPaint() } function onPetChanged() { dug.requestPaint() } }
                }
                MouseArea {                            // call it here
                    x: room.cx - room.rx; y: room.cy - room.ry; width: 2 * room.rx; height: 2 * room.ry
                    enabled: !root.asleep
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: { if (root.hidden >= 0) root.lookIn(room.index); else rabbit.go(room.index) }
                }
                Canvas {                               // moss, where it sleeps
                    visible: room.nest
                    x: room.cx - 62
                    y: room.cy + room.ry - 20
                    width: 124
                    height: 16
                    onPaint: {
                        const c = getContext("2d")
                        c.reset()
                        let r = 5
                        const next = () => (r = (r * 16807) % 2147483647) / 2147483647
                        for (let i = 0; i < 136; i++) {
                            const a = next() * 2 - 1
                            c.fillStyle = ["#5e7350", "#8fae7a", "#43533a"][i % 3]
                            c.fillRect(Math.round((62 + a * 58) / 2) * 2, Math.round((13 - next() * 11 * (1 - a * a)) / 2) * 2, 4, 2)
                        }
                    }
                }
                Row {                                  // what the day left there
                    id: things
                    spacing: 10
                    readonly property real most: room.now ? 92 : room.nest ? 76 : 100
                    x: room.now ? room.cx - 104 : room.nest ? room.cx - 82 : room.cx - Math.min(width, most) / 2
                    y: room.cy + room.ry - (room.now ? 40 : 32)
                    scale: Math.min(1, most / Math.max(1, width))
                    transformOrigin: Item.Left
                    Repeater {
                        model: room.it.finds.filter(f => !(root.carried === f && rabbit.errand.from === room.it.n))      // not what it has in its mouth
                        Canvas {
                            id: thing
                            required property string modelData
                            readonly property var what: Life.THINGS[modelData]
                            width: what.rows[0].length * 3
                            height: 18
                            Accessible.role: Accessible.Graphic
                            Accessible.name: Life.told(modelData)
                            onPaint: {
                                const c = getContext("2d")
                                c.reset()
                                what.rows.forEach((line, j) => { for (let i = 0; i < line.length; i++) if (line[i] !== ".") { c.fillStyle = Life.COLORS[line[i]]; c.fillRect(i * 3, j * 3, 3, 3) } })
                            }
                            MouseArea { anchors.fill: parent; anchors.margins: -4; acceptedButtons: Qt.NoButton; hoverEnabled: true; 
                                onContainsMouseChanged: if (containsMouse) { root.hintRoom = room.index; root.hint = Life.told(thing.modelData) } else if (root.hint === Life.told(thing.modelData)) root.hintRoom = -1 }
                        }
                    }
                }
                Word {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: room.cy + room.ry + 5
                    color: root.dim
                    font.pixelSize: 12
                    text: root.hintRoom === room.index ? root.hint : room.nest ? Life.label(room.it, root.today) + "  ·  its nest" : Life.label(room.it, root.today)
                }
            }
        }
        // The rabbit, on the list's own ground, so it scrolls with the rooms. It is small in the old ones and in the tunnels.
        HareSprite {
            id: rabbit
            property int room: root.asleep && root.nest < root.pet.rooms.length ? root.nest : 0
            property int to: room                          // the next room on its way, and how far along it is
            property real way: 0
            property int goal: room
            property string wants: ""                      // what to do once it is home
            property var errand: null                      // { from, to, thing }: carrying a gift to its nest
            property bool holds: false
            property var tracks: []
            readonly property bool walking: to !== room
            readonly property real side: root.leftSide ? 1 : -1
            // where in a room it stands: beside what lies there
            function spot(i) { return root.middle(i) + (i === 0 ? 32 : i === root.nest ? 44 : 34) }
            readonly property real along: 1.5 * way * (1 - way) + way * way * way       // the tunnel's own curve, across
            readonly property real down: way * way * (3 - 2 * way)                      // and up or down
            readonly property real foot: (root.floorAt(room) - 6) + (root.floorAt(to) - root.floorAt(room)) * down
            pixel: (room === 0 && way < .35) || (to === 0 && way > .65) ? root.pixel : Math.max(2, root.pixel - 1)
            x: Math.round(spot(room) + (spot(to) - spot(room)) * along - width / 2)
            y: Math.round(foot - 45 * pixel)
            z: 5
            facingLeft: walking ? spot(to) < spot(room) : true
            sleeping: root.asleep && !walking
            still: Config.reducedMotion
            head: root.worn.head
            body: root.worn.body
            dye: Config.hareDye
            food: ({ leaf: "#8fae7a", wool: "#e58aa8" })[root.gave] || "#f2b01e"

            function go(i) {
                if (i < 0 || i >= root.pet.rooms.length || (i !== goal && root.asleep)) return
                goal = i
                if (!walking) step()
            }
            function home() { drop(); if (room === 0 && !walking) arrived(); else go(0) }
            function drop() { errand = null; holds = false }
            function step() {
                if (still) room = to = goal
                if (room === goal) { arrived(); return }
                to = room + (goal > room ? 1 : -1)
                play("walk")
            }
            function arrived() {
                if (wants !== "" && room === 0) { const w = wants; wants = ""; play(w); return }
                if (errand && errand.thing === "ball" && room === 0 && errand.from === errand.to) { drop(); play("play"); root.acted("fetch"); ball.rest(); return }
                if (!errand) { play("sniff"); return }
                const here = root.roomAt(room).n
                if (!holds && here === errand.from) { holds = true; const to = errand.to; goal = root.pet.rooms.length - 1 - root.pet.rooms.findIndex(r => r.n === to); step() }
                else if (holds && here === errand.to) { const e = errand; drop(); if (e.thing === "ball") { ball.rest(); root.acted("fetch") } else root.delivered(e); play("sniff") }
                else drop()
            }
            function under(i) {                            // it hides: nothing of it over the ground, but for its ears now and then
                tracks = []
                buried = Shape.H
                room = to = goal = i
                way = 0
            }
            Timer { running: root.hidden >= 0 && !Config.reducedMotion; interval: rabbit.buried < Shape.H ? 700 : 2300; repeat: true
                    onTriggered: rabbit.buried = rabbit.buried < Shape.H ? Shape.H : 31 }
            HareTouch { anchors.fill: parent; anchors.topMargin: 10 * rabbit.pixel; enabled: root.hidden < 0; acceptedButtons: Qt.NoButton; onStroked: rabbit.stroke() }
            function stroke() {
                if (sleeping || walking || errand || wants !== "") return
                if (pose === "stroke") frame = Math.min(frame, 6)
                else { play("stroke"); root.acted("stroke") }
            }
            onFrameChanged: {                              // a hop moves it, as on the desktop
                if (!walking || pose !== "walk" || frame < 2 || frame > 6) return
                const far = Math.abs(spot(to) - spot(room))
                way = Math.min(1, way + [3, 8, 11, 8, 3][frame - 2] * 1.6 / far)
                if (frame === 6) tracks = tracks.concat([[x + width / 2, foot]]).slice(-6)
            }
            onPoseChanged: if (pose === "rest" && walking) Qt.callLater(on)
            function on() {
                if (!walking || pose !== "rest") return
                if (way < 1) { play("walk"); return }
                room = to
                way = 0
                step()
            }
            // left alone: to its nest with a gift, to look at something old, back home, or digging
            Timer {
                interval: 4600 + Math.floor(Math.random() * 3800)
                repeat: true
                running: root.visible && rabbit.waiting && !rabbit.walking && !root.naming && !root.wardrobe && root.hidden < 0 && !digsIn.running && !ball.flying
                onTriggered: {
                    interval = 4600 + Math.floor(Math.random() * 3800)
                    const e = Life.errand(root.pet, 4), rooms = root.pet.rooms.length, luck = Math.random()
                    if (e && luck < .5) { rabbit.errand = e; rabbit.holds = false; rabbit.go(rooms - 1 - root.pet.rooms.findIndex(r => r.n === e.from)); return }
                    if (rabbit.room === 0 && Life.phase(root.pet, root.now) === "digging" && luck < .8) { rabbit.play("dig"); return }
                    if (rabbit.room > 0 && luck > .7) rabbit.go(0)
                    else if (rooms > 1 && luck > .35) rabbit.go(Math.max(0, Math.min(rooms - 1, 3, rabbit.room + (Math.random() < .5 ? -1 : 1))))
                }
            }
            Canvas {                                       // what it carries, in its mouth
                visible: rabbit.holds
                readonly property var what: rabbit.errand && rabbit.errand.thing === "ball" ? Life.BALL : Life.THINGS[rabbit.errand ? rabbit.errand.thing : "leaf"]
                onWhatChanged: requestPaint()
                width: 14
                height: 14
                x: rabbit.facingLeft ? -4 : rabbit.width - 10
                y: (rabbit.shape === "hop" ? 23 : 27) * rabbit.pixel - rabbit.rise * rabbit.pixel
                onPaint: {
                    const c = getContext("2d")
                    c.reset()
                    what.rows.forEach((line, j) => { for (let i = 0; i < line.length; i++) if (line[i] !== ".") { c.fillStyle = Life.COLORS[line[i]]; c.fillRect(i * 2, j * 2, 2, 2) } })
                }
            }
        }
        HareBall {
            id: ball
            parent: rooms.contentItem
            burrow: root
            still: Config.reducedMotion
            z: 7
            visible: !root.naming && root.carried !== "ball" && rabbit.pose !== "play" && root.hidden < 0
            Component.onCompleted: rest()
            onTaken: if (rabbit.errand) rabbit.drop()
            onThrown: room => {
                if (root.asleep) { rest(); return }
                rabbit.wants = ""
                rabbit.errand = { from: root.roomAt(room).n, to: root.roomAt(0).n, thing: "ball" }
                rabbit.holds = false
                rabbit.go(room)
            }
            Connections { target: root; function onLeftSideChanged() { ball.rest() } }
        }
        Repeater {                                         // the heaps it may be behind
            model: root.hidden >= 0 ? root.last + 1 : 0
            Canvas {
                required property int index
                parent: rooms.contentItem
                visible: root.tried.indexOf(index) < 0
                z: 6
                width: 96
                height: 24
                x: rabbit.spot(index) - 48
                y: root.floorAt(index) - 27
                onPaint: {
                    const c = getContext("2d")
                    c.reset()
                    let r = 11 + index * 7
                    const next = () => (r = (r * 16807) % 2147483647) / 2147483647
                    for (let i = 0; i < 48; i++) {
                        const top = Math.round((1 - Math.pow((i - 23.5) / 24, 2)) * 8 + next() * 2.4)
                        for (let j = 0; j < top; j++) { c.fillStyle = j === top - 1 ? "#8b8174" : ["#3a322b", "#2c2621", "#4a4037"][Math.floor(next() * 3)]; c.fillRect(i * 2, 22 - j * 2, 2, 2) }
                    }
                }
            }
        }
        Repeater {                                         // where it has just been
            model: rabbit.tracks.length
            Item {
                required property int index
                parent: rooms.contentItem
                readonly property var at: rabbit.tracks[index] || [0, 0]
                x: at[0]; y: at[1] - 2; opacity: (index + 1) / 8
                Rectangle { width: 4; height: 2; color: root.wall }
                Rectangle { x: 7; y: 2; width: 4; height: 2; color: root.wall }
            }
        }
    }
}
