// PatchbayPanel.qml — PATCHBAY (PRESETS D58): what happens on the left, what is done on the right, cables between them.
// Pull a cable from one socket to another (or click one socket, then the other); click a cable or a box to change it in
// the strip below. What it means and how it works: services/Cables.qml.
import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "wires"
    defaultWidth: 760
    defaultHeight: 540
    minWidth: 560
    minHeight: 380
    solid: true
    subtitle: (Cables.cables.length === 1 ? "1 cable" : Cables.cables.length + " cables")
        + (ZoriaFs.mounted ? "" : " · waiting: ZORIAFS is not running")

    property string cable: ""                 // the chosen cable, or
    property string side: ""                  // the chosen box ("from" | "to" and its id; id "" = a new one is being added)
    property string boxId: ""
    readonly property var chosenCable: Cables.cables.find(c => c.id === cable) || null
    readonly property var chosenBox: side !== "" && boxId !== "" ? Cables.box(side, boxId) : null
    readonly property bool adding: side !== "" && boxId === ""
    function choose(cableId, s, id) { cable = cableId; side = s; boxId = id }

    readonly property int rowH: Theme.px(68)
    readonly property int boxW: Math.min(Theme.px(230), Math.round(board.width * 0.32))
    readonly property int boxH: Theme.px(54)
    readonly property int edge: Theme.px(14)
    readonly property bool cut: Config.surfaceStyle === "hud" && Theme.radius === 0
    // where a socket is, in the field
    function spot(s, id) {
        const i = Cables[s].findIndex(b => b.id === id)
        return Qt.point(s === "from" ? edge + boxW : field.width - edge - boxW, edge + i * rowH + boxH / 2)
    }
    function boxAt(s, x, y) {
        const i = Math.floor((y - edge) / rowH), b = Cables[s][i]
        const inside = s === "from" ? x < edge + boxW + 28 : x > field.width - edge - boxW - 28
        return b && inside && y - edge - i * rowH <= boxH ? b.id : ""
    }
    function bend(a, b) { return Math.max(Theme.px(36), Math.abs(b.x - a.x) * 0.45) }
    function along(a, b, t) {                  // a point of the cable from a to b
        const k = bend(a, b), u = 1 - t
        return Qt.point(u * u * u * a.x + 3 * u * u * t * (a.x + k) + 3 * u * t * t * (b.x - k) + t * t * t * b.x,
                        u * u * u * a.y + 3 * u * u * t * a.y + 3 * u * t * t * b.y + t * t * t * b.y)
    }
    function cableAt(x, y) {
        let best = "", near = 11
        for (const c of Cables.cables) {
            const a = spot("from", c.from), b = spot("to", c.to)
            let p = a
            for (let i = 1; i <= 32; i++) {
                const q = along(a, b, i / 32), dx = q.x - p.x, dy = q.y - p.y, l2 = dx * dx + dy * dy
                const t = l2 > 0 ? Math.max(0, Math.min(1, ((x - p.x) * dx + (y - p.y) * dy) / l2)) : 0
                const d = Math.hypot(x - p.x - t * dx, y - p.y - t * dy)
                if (d < near) { near = d; best = c.id }
                p = q
            }
        }
        return best
    }

    // a cable being pulled: from which socket, and where its loose end is. `held`: clicked, not pulled; it waits for a second click
    property var pull: null                    // { side, id, x, y, held }
    function reach(s, id) {                    // the loose end came to this box
        if (!pull || s === pull.side) return false
        const got = s === "to" ? Cables.plug(pull.id, id) : Cables.plug(id, pull.id)
        pull = null
        if (got !== "") choose(got, "", "")
        return true
    }

    component Wire: Shape {
        id: wire
        property point a
        property point b
        property color ink: Theme.fgDim
        property real thick: 1.5
        property bool dashed: false
        readonly property real k: root.bend(a, b)
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: wire.ink
            strokeWidth: wire.thick
            strokeStyle: wire.dashed ? ShapePath.DashLine : ShapePath.SolidLine
            dashPattern: [4, 3]
            fillColor: "transparent"
            capStyle: ShapePath.FlatCap
            startX: wire.a.x; startY: wire.a.y
            PathCubic { x: wire.b.x; y: wire.b.y; control1X: wire.a.x + wire.k; control1Y: wire.a.y; control2X: wire.b.x - wire.k; control2Y: wire.b.y }
        }
    }

    component Socketed: Item {
        id: jack
        required property var modelData
        required property int index
        required property string which
        readonly property bool out: which === "from"
        readonly property bool chosen: root.side === which && root.boxId === modelData.id
        readonly property bool wired: Cables.cables.some(c => c[which] === modelData.id)
        readonly property bool wanted: !!root.pull && root.pull.side !== which && root.boxAt(which, root.pull.x, root.pull.y) === modelData.id
        readonly property color ink: chosen || wanted ? Theme.accent : wired ? Theme.line : Theme.lineDim
        x: out ? root.edge : field.width - root.edge - root.boxW
        y: root.edge + index * root.rowH
        width: root.boxW
        height: root.boxH
        Accessible.role: Accessible.Button
        Accessible.name: Cables.titleOf(which, modelData) + " " + Cables.wordsOf(which, modelData)
        Rectangle {
            visible: !root.cut
            anchors.fill: parent
            radius: Math.min(Theme.radius, 10)
            color: Theme.bgAlt
            border.width: jack.chosen || jack.wanted ? 2 : 1
            border.color: jack.ink
        }
        Shape {
            visible: root.cut
            anchors.fill: parent
            ShapePath {
                strokeColor: jack.ink
                strokeWidth: jack.chosen || jack.wanted ? 2 : 1
                fillColor: Theme.bgAlt
                startX: 8; startY: 0.5
                PathLine { x: jack.width - 0.5; y: 0.5 }
                PathLine { x: jack.width - 0.5; y: jack.height - 0.5 }
                PathLine { x: 0.5; y: jack.height - 0.5 }
                PathLine { x: 0.5; y: 8 }
                PathLine { x: 8; y: 0.5 }
            }
        }
        Column {
            anchors.verticalCenter: parent.verticalCenter
            x: Theme.px(14)
            width: parent.width - Theme.px(28)
            spacing: 2
            Txt { width: parent.width; elide: Text.ElideRight; text: Cables.titleOf(jack.which, jack.modelData) }
            Txt { width: parent.width; elide: Text.ElideRight; text: Cables.wordsOf(jack.which, jack.modelData); color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: if (!root.reach(jack.which, jack.modelData.id)) { board.forceActiveFocus(); root.pull = null; root.choose("", jack.which, jack.modelData.id) }
        }
        Rectangle {
            id: hole
            width: Theme.px(13); height: width; radius: width / 2
            x: (jack.out ? parent.width : 0) - width / 2
            anchors.verticalCenter: parent.verticalCenter
            color: jack.wired || holeArea.containsMouse || (root.pull && root.pull.id === jack.modelData.id) ? (jack.wanted ? Theme.accent : Theme.fg) : Theme.bg
            border.width: 1
            border.color: jack.wanted ? Theme.accent : Theme.fg
            MouseArea {
                id: holeArea
                property point from
                property bool moved: false
                anchors.fill: parent
                anchors.margins: -Theme.px(9)
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.CrossCursor
                onPressed: ev => {
                    if (root.reach(jack.which, jack.modelData.id)) { moved = true; return }
                    const p = mapToItem(field, ev.x, ev.y)
                    from = p; moved = false
                    root.pull = { side: jack.which, id: jack.modelData.id, x: p.x, y: p.y, held: false }
                }
                onPositionChanged: ev => {
                    if (!pressed || !root.pull) return
                    const p = mapToItem(field, ev.x, ev.y)
                    if (Math.hypot(p.x - from.x, p.y - from.y) > 5) moved = true
                    root.pull = { side: jack.which, id: jack.modelData.id, x: p.x, y: p.y, held: false }
                }
                onReleased: {
                    if (!root.pull) return
                    if (!moved) { root.pull = { side: jack.which, id: jack.modelData.id, x: root.pull.x, y: root.pull.y, held: true }; return }
                    const other = jack.out ? "to" : "from", id = root.boxAt(other, root.pull.x, root.pull.y)
                    if (id === "" || !root.reach(other, id)) root.pull = null
                }
                onCanceled: root.pull = null
            }
        }
    }

    component Field: Rectangle {
        property alias text: input.text
        property alias input: input
        property string placeholder: ""
        signal accepted()
        implicitHeight: Theme.px(28)
        color: Theme.bgAlt
        radius: Math.min(Theme.radius, 6)
        border.width: 1
        border.color: input.activeFocus ? Theme.line : Theme.lineDim
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            verticalAlignment: TextInput.AlignVCenter
            color: Theme.fg
            selectionColor: Theme.fg
            selectedTextColor: Theme.bg
            font.family: Theme.font
            font.pixelSize: Theme.fontNormal
            clip: true
            maximumLength: 500
            onAccepted: parent.accepted()
            Txt { anchors.fill: parent; visible: input.text === ""; text: input.parent.placeholder; color: Theme.fgFaint; elide: Text.ElideRight }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        Rectangle {
            id: board
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.alpha(Theme.bgAlt, 0.35)
            radius: Math.min(Theme.radius, 10)
            border.width: 1
            border.color: Theme.lineDim
            focus: true
            Keys.onDeletePressed: {
                if (root.chosenCable) Cables.unplug(root.cable)
                else if (root.chosenBox) Cables.remove(root.side, root.boxId)
            }

            Flickable {
                id: flick
                anchors.fill: parent
                anchors.margins: 1
                clip: true
                contentHeight: field.height
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height

                Item {
                    id: field
                    width: flick.width
                    height: Math.max(flick.height, root.edge * 2 + Math.max(Cables.from.length, Cables.to.length) * root.rowH + Theme.px(34))

                    MouseArea {                // the ground: a click takes a cable, or lets go of everything
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: root.pull ? Qt.CrossCursor : over !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
                        property string over: ""
                        onPositionChanged: ev => {
                            over = root.pull ? "" : root.cableAt(ev.x, ev.y)
                            if (root.pull && root.pull.held) root.pull = { side: root.pull.side, id: root.pull.id, x: ev.x, y: ev.y, held: true }
                        }
                        onClicked: ev => {
                            board.forceActiveFocus()
                            if (root.pull) { root.pull = null; return }
                            root.choose(root.cableAt(ev.x, ev.y), "", "")
                        }
                    }

                    Repeater {
                        model: Cables.cables
                        delegate: Item {
                            id: line
                            required property var modelData
                            readonly property bool chosen: root.cable === modelData.id
                            // the lists are read here, so an end moves when a box before it goes
                            readonly property point a: (Cables.from, field.width, root.boxW, root.spot("from", modelData.from))
                            readonly property point b: (Cables.to, field.width, root.boxW, root.spot("to", modelData.to))
                            anchors.fill: parent
                            Wire {
                                a: line.a; b: line.b
                                ink: line.chosen ? Theme.accent : line.modelData.off ? Theme.fgFaint : Theme.fgDim
                                thick: line.chosen ? 2.5 : 1.5
                                dashed: line.modelData.off
                            }
                            // what goes through it, for a moment
                            property real way: -1
                            readonly property point at: way >= 0 ? root.along(a, b, way) : a
                            Rectangle { visible: line.way >= 0; width: Theme.px(9); height: width; x: line.at.x - width / 2; y: line.at.y - height / 2; color: Theme.accent; radius: root.cut ? 0 : width / 2 }
                            NumberAnimation { id: go; target: line; property: "way"; from: 0; to: 1; duration: 600; easing.type: Easing.InOutQuad; onStopped: line.way = -1 }
                            Connections { target: Cables; function onFired(id) { if (id === line.modelData.id && !Config.reducedMotion) go.restart() } }
                        }
                    }
                    Repeater { model: Cables.from; delegate: Socketed { which: "from" } }
                    Repeater { model: Cables.to; delegate: Socketed { which: "to" } }
                    Wire {
                        visible: !!root.pull
                        readonly property point fixed: root.pull ? root.spot(root.pull.side, root.pull.id) : Qt.point(0, 0)
                        readonly property point loose: root.pull ? Qt.point(root.pull.x, root.pull.y) : Qt.point(0, 0)
                        a: root.pull && root.pull.side === "to" ? loose : fixed
                        b: root.pull && root.pull.side === "to" ? fixed : loose
                        ink: Theme.accent
                        thick: 2
                        dashed: true
                    }
                    Btn {
                        x: root.edge; width: root.boxW
                        y: root.edge + Cables.from.length * root.rowH
                        label: "+ when…"
                        active: root.adding && root.side === "from"
                        onClicked: root.choose("", "from", "")
                    }
                    Btn {
                        x: field.width - root.edge - root.boxW; width: root.boxW
                        y: root.edge + Cables.to.length * root.rowH
                        label: "+ do…"
                        active: root.adding && root.side === "to"
                        onClicked: root.choose("", "to", "")
                    }
                }
            }
        }

        // ---- the strip: what is chosen, and what can be done with it
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                visible: !!root.chosenCable
                Layout.fillWidth: true
                spacing: 6
                Btn { label: "TEST"; enabled: ZoriaFs.mounted && !!root.chosenCable && !root.chosenCable.off; onClicked: Cables.test(root.cable) }
                Btn { label: root.chosenCable && root.chosenCable.off ? "RESUME" : "PAUSE"; onClicked: Cables.pause(root.cable, !root.chosenCable.off) }
                Btn { label: "UNPLUG"; danger: true; onClicked: Cables.unplug(root.cable) }
                Txt { Layout.fillWidth: true; elide: Text.ElideRight; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; text: root.chosenCable ? (Cables.cables, Cables.ruleText(root.chosenCable)) : "" }
            }

            RowLayout {
                visible: !!root.chosenBox
                Layout.fillWidth: true
                spacing: 6
                readonly property var kind: root.chosenBox ? Cables.kindOf(root.side, root.chosenBox.kind) : null
                id: boxRow
                Txt { text: boxRow.kind ? boxRow.kind.title : "" }
                Field {
                    id: words
                    visible: !!boxRow.kind && !!boxRow.kind.free
                    Layout.fillWidth: true
                    placeholder: boxRow.kind && boxRow.kind.free ? boxRow.kind.free : ""
                    // taken when you press Enter or go elsewhere, not at every letter
                    property string side: ""
                    property string boxId: ""
                    function take() { const b = side !== "" ? Cables.box(side, boxId) : null; if (b && b.value !== text) Cables.set(side, boxId, text) }
                    function show() {
                        take()
                        const b = root.side !== "" && root.boxId !== "" ? Cables.box(root.side, root.boxId) : null      // not chosenBox: it may not have followed yet
                        side = b ? root.side : ""; boxId = b ? root.boxId : ""
                        text = b ? b.value : ""
                    }
                    onAccepted: take()
                    input.onActiveFocusChanged: if (!input.activeFocus) take()
                    Connections {
                        target: root
                        function onBoxIdChanged() { words.show(); Qt.callLater(() => { if (words.visible && root.chosenBox) words.input.forceActiveFocus() }) }
                        function onSideChanged() { words.show() }
                        function onChosenBoxChanged() { if (root.chosenBox && words.boxId === root.boxId && !words.input.activeFocus) words.text = root.chosenBox.value }
                    }
                }
                Item { Layout.fillWidth: true; visible: !words.visible }
                Btn { label: "REMOVE"; danger: true; onClicked: Cables.remove(root.side, root.boxId) }
            }
            Flickable {                        // what it can be set to; a long list scrolls
                visible: root.adding || (!!root.chosenBox && picks.count > 0)
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(choices.implicitHeight, Theme.px(96))
                contentHeight: choices.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Flow {
                    id: choices
                    width: parent.width
                    spacing: 4
                    Repeater {
                        id: picks
                        model: root.adding ? (root.side === "from" ? Cables.events : Cables.actions).map(k => [k.kind, k.title])
                             : boxRow.kind ? boxRow.kind.choices.map(c => [c[0], root.chosenBox && root.chosenBox.kind === "panel" ? Panels.label(c[0].split(" ")[0]) + " " + c[1] : c[1]]) : []
                        delegate: Btn {
                            required property var modelData
                            label: modelData[1]
                            active: !root.adding && !!root.chosenBox && root.chosenBox.value === modelData[0]
                            onClicked: {
                                if (root.adding) { const s = root.side; root.choose("", s, Cables.add(s, modelData[0])) }
                                else { words.text = modelData[0]; Cables.set(root.side, root.boxId, modelData[0]) }
                            }
                        }
                    }
                }
            }
            Txt {
                visible: text !== ""
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontSmall
                color: Cables.problem !== "" ? Theme.critical : Theme.fgDim
                text: Cables.problem !== "" ? Cables.problem
                    : root.chosenCable || root.chosenBox || root.adding ? ""
                    : "Pull a cable from a socket on the left to one on the right. Click a box to change it, a cable to test it."
            }
        }
    }
}
