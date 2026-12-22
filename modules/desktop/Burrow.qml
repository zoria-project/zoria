// Burrow.qml — under the desktop: a room for each day, joined by a tunnel, with what the day left in it. The rabbit is in
// today's; beside it, what it would like and what you can do. Opened by clicking the rabbit (DesktopHare.qml).
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.components
import "burrow.js" as Life

PanelWindow {
    id: root
    required property var pet
    required property real now
    property int pixel: 3
    property bool leftSide: false
    property int bottomGap: 0
    signal acted(string action)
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
    readonly property int deep: 236                    // the earth's height, without the way in above it
    readonly property int sky: 26
    property bool naming: petName === "" && pet.bond === 0 && pet.rooms.length < 2      // asked once, the first day
    property int hintRoom: -1                          // the thing under the pointer: which room, and what it is
    property string hint: ""
    property string gave: "carrot"
    property Item sprite: null                         // the rabbit in today's room; none while that is scrolled away

    function react(action) { if (sprite) sprite.play(action) }
    function centre(n) { return sky + [84, 142, 92, 134][((n % 4) + 4) % 4] }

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
                        c.ellipse(width - (root.leftSide ? width - 20 : 160), root.sky + 176, 132, 44)
                        c.stroke()
                    }
                }
                Column {
                    x: 24
                    y: root.sky + 30
                    width: parent.width - 48
                    spacing: 5
                    Word { visible: !root.naming; width: parent.width; elide: Text.ElideRight; font.pixelSize: 16; font.bold: true; text: root.petName || "No name yet" }
                    Word { visible: !root.naming; color: root.dim; text: "day " + Life.days(root.pet, root.now) + (Life.found(root.pet) ? "  ·  " + Life.found(root.pet) : "") }
                    Word { visible: !root.naming; text: Life.says(root.pet, root.now) }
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
                        Act { visible: !root.asleep && root.pet.wish >= 0; text: "LEAVE IT"; onClicked: root.acted("leave") }
                    }
                }
                Row {
                    x: 24
                    y: parent.height - 34
                    spacing: 18
                    Act { text: root.petName === "" ? "name it" : "rename"; visible: !root.naming; font.bold: false; font.pixelSize: 12; onClicked: root.naming = true }
                    Act { text: "other side"; font.bold: false; font.pixelSize: 12; onClicked: root.moveRequested() }
                    Act { text: "hide the rabbit"; font.bold: false; font.pixelSize: 12; onClicked: root.hideRequested() }
                }
                Act { x: parent.width - 34; y: root.sky + 10; text: "×"; font.pixelSize: 20; Accessible.name: "Close the burrow"; onClicked: root.dismissed() }
            }

            delegate: Item {
                id: room
                required property int index
                readonly property var it: root.pet.rooms[root.pet.rooms.length - 1 - index] || ({ n: 0, day: root.today, finds: [], away: 0 })
                readonly property bool now: index === 0
                readonly property bool last: index === root.pet.rooms.length - 1
                readonly property real rx: now ? 118 : 70
                readonly property real ry: now ? 68 : 36
                readonly property real cx: width / 2
                readonly property real cy: now ? root.sky + 132 : root.centre(it.n)
                // the neighbours' heights: a tunnel leaves this room where the next one's begins
                readonly property real older: root.centre(it.n - 1)
                readonly property real newer: index === 1 ? root.sky + 132 : root.centre(it.n + 1)
                width: now ? 280 : 214
                height: rooms.height
                Canvas {
                    id: dug
                    anchors.fill: parent
                    onPaint: {
                        const c = getContext("2d")
                        c.reset()
                        const half = room.width / 2, side = root.leftSide ? 1 : -1       // older rooms lie this way
                        function way(to, dir) {                    // to the shared edge, level where the two meet
                            const mid = (room.cy + to) / 2
                            c.beginPath()
                            c.moveTo(room.cx, room.cy)
                            c.bezierCurveTo(room.cx + dir * half * .55, room.cy, room.cx + dir * half * .7, mid, room.cx + dir * (half + 4), mid)
                            c.stroke()
                        }
                        for (const layer of [[4, "#8b8174"], [0, "#030303"]]) {
                            c.strokeStyle = c.fillStyle = layer[1]
                            c.lineWidth = 24 + layer[0]
                            if (!room.last) way(room.older, side)
                            if (!room.now) way(room.newer, -side)
                            else {                                 // the way in, from the ground above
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
                Row {                                  // what the day left there
                    id: things
                    spacing: 10
                    x: room.now ? (root.leftSide ? room.cx - 100 : room.cx + 100 - width) : room.cx - width / 2
                    y: room.now ? room.cy + 14 : room.cy - 8
                    scale: room.now && width > 62 ? 62 / width : 1
                    transformOrigin: root.leftSide ? Item.Left : Item.Right
                    Repeater {
                        model: room.it.finds
                        Canvas {
                            id: thing
                            required property string modelData
                            readonly property var what: Life.THINGS[modelData]
                            width: what.rows[0].length * 3
                            height: 18
                            Accessible.role: Accessible.Graphic
                            Accessible.name: what.name
                            onPaint: {
                                const c = getContext("2d")
                                c.reset()
                                what.rows.forEach((line, j) => { for (let i = 0; i < line.length; i++) if (line[i] !== ".") { c.fillStyle = Life.COLORS[line[i]]; c.fillRect(i * 3, j * 3, 3, 3) } })
                            }
                            MouseArea { anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; 
                                onContainsMouseChanged: if (containsMouse) { root.hintRoom = room.index; root.hint = thing.what.name } else if (root.hint === thing.what.name) root.hintRoom = -1 }
                        }
                    }
                }
                Loader {
                    active: room.now
                    x: room.cx - width / 2 + (root.leftSide ? 30 : -30)
                    y: room.cy + 60 - height
                    sourceComponent: HareSprite {
                        pixel: root.pixel
                        facingLeft: !root.leftSide
                        sleeping: root.asleep
                        still: Config.reducedMotion
                        food: ({ leaf: "#8fae7a", wool: "#e58aa8" })[root.gave] || "#f2b01e"
                        Component.onCompleted: root.sprite = this
                        Component.onDestruction: if (root.sprite === this) root.sprite = null
                    }
                }
                Word {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: room.cy + room.ry + 5
                    color: root.dim
                    font.pixelSize: 12
                    text: root.hintRoom === room.index ? root.hint : Life.label(room.it, root.today)
                }
            }
        }
        Timer {
            interval: 4200
            repeat: true
            running: root.visible && !Config.reducedMotion && !root.asleep && Life.phase(root.pet, root.now) === "digging"
            onTriggered: if (root.sprite && root.sprite.waiting) root.sprite.play("dig")
        }
    }
}
