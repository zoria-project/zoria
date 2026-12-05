// NoxNetwork.qml — NOX's tasks as a network (PRESETS D40, the user's call: "the network is the tasks, literally"): the
// request on the left, the tasks it split into in layers after what they depend on, the edges as arcs. The task in hand
// glows; its tool calls circle it as satellites (running, done, failed, refused, waiting for you). Done tasks are solid,
// the ones to come hollow, dropped ones crossed out.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    clip: true

    // the goal and the tasks, with a depth each: the goal 0, a task one more than the deepest of what it waits for
    readonly property var nodes: {
        const list = Nox.tasks.slice()
        if (!list.some(t => t.id === "goal") && list.length > 0) {
            const first = Nox.messages.find(m => m.role === "user")
            list.unshift({ id: "goal", title: first ? first.text.split("\n")[0] : "request", state: "doing", deps: [] })
        }
        const byId = {}
        for (const t of list) byId[t.id] = t
        const depth = {}
        function d(id, seen) {
            if (depth[id] !== undefined) return depth[id]
            if (id === "goal") return (depth[id] = 0)
            if (seen.indexOf(id) >= 0) return 1                          // a loop in what the model wrote: cut it
            const t = byId[id]
            const deps = t ? t.deps.filter(x => byId[x] !== undefined) : []
            let m = 0
            for (const x of deps.length ? deps : ["goal"]) m = Math.max(m, d(x, seen.concat([id])))
            return (depth[id] = m + 1)
        }
        for (const t of list) d(t.id, [])
        const cols = {}
        for (const t of list) (cols[depth[t.id]] = cols[depth[t.id]] || []).push(t.id)
        const maxDepth = Math.max(0, ...Object.keys(cols).map(Number))
        return list.map(t => ({ id: t.id, title: t.title, state: t.state, deps: t.deps.filter(x => byId[x] !== undefined),
                                depth: depth[t.id], row: cols[depth[t.id]].indexOf(t.id), rows: cols[depth[t.id]].length, maxDepth: maxDepth }))
    }
    readonly property int margin: 24
    readonly property int labelW: 140                           // a task's title under its dot; the last column keeps half of it inside
    function px(n) {
        const usable = width - margin - 110 - (labelW / 2 + 4)
        return n.depth === 0 ? margin + 50 : margin + 110 + (n.maxDepth <= 1 ? usable / 2 : (n.depth - 1) * usable / Math.max(1, n.maxDepth - 1))
    }
    function py(n) { return margin + (n.row + 0.5) * (height - 2 * margin) / n.rows }
    function node(id) { return nodes.find(n => n.id === id) }

    readonly property var active: nodes.find(n => n.state === "doing" && n.id !== "goal") || null
    // the tool calls of the task in hand (or, with none, the latest ones), at most eight
    readonly property var satellites: {
        const mine = active ? Nox.tools.filter(t => t.task === active.id) : Nox.tools.filter(t => t.task === "")
        return mine.slice(-8)
    }
    function stateColor(s) {
        return s === "running" ? Theme.accent : s === "error" ? Theme.critical : s === "waiting" ? Theme.amber
             : s === "denied" ? Theme.fgFaint : Theme.fgDim
    }
    function css(c, a) { return "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255) + "," + Math.round(c.b * 255) + "," + (a === undefined ? c.a : a) + ")" }

    Canvas {
        id: edges
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.lineWidth = 1
            for (const n of root.nodes) {
                for (const depId of (n.deps.length ? n.deps : (n.id === "goal" ? [] : ["goal"]))) {
                    const from = root.node(depId)
                    if (!from) continue
                    const x0 = root.px(from) + (from.id === "goal" ? 52 : 8), y0 = root.py(from), x1 = root.px(n) - 8, y1 = root.py(n)
                    const hot = root.active && n.id === root.active.id
                    ctx.strokeStyle = hot ? root.css(Theme.accent, 0.9) : n.state === "todo" ? root.css(Theme.fgFaint, 0.6) : root.css(Theme.fgDim, 0.55)
                    if (ctx.setLineDash) ctx.setLineDash(n.state === "todo" || n.state === "dropped" ? [3, 3] : [])
                    ctx.beginPath()
                    ctx.moveTo(x0, y0)
                    const mx = (x0 + x1) / 2
                    ctx.bezierCurveTo(mx, y0, mx, y1, x1, y1)
                    ctx.stroke()
                }
            }
            if (root.active) {                                          // threads from the task in hand to its tools
                const ax = root.px(root.active), ay = root.py(root.active)
                if (ctx.setLineDash) ctx.setLineDash([])
                root.satellites.forEach((t, i) => {
                    const a = -Math.PI / 2 + i * 2 * Math.PI / Math.max(1, root.satellites.length)
                    ctx.strokeStyle = root.css(root.stateColor(t.state), 0.5)
                    ctx.beginPath(); ctx.moveTo(ax + 9 * Math.cos(a), ay + 9 * Math.sin(a)); ctx.lineTo(ax + 30 * Math.cos(a), ay + 30 * Math.sin(a)); ctx.stroke()
                })
            }
        }
        Connections { target: root; function onNodesChanged() { edges.requestPaint() } function onSatellitesChanged() { edges.requestPaint() } }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }

    // ------------------------------------------------------------------ the nodes
    Repeater {
        model: root.nodes
        Item {
            id: nd
            required property var modelData
            readonly property bool goal: modelData.id === "goal"
            readonly property bool hot: root.active !== null && modelData.id === root.active.id
            x: root.px(modelData) - (goal ? 52 : 8)
            y: root.py(modelData) - (goal ? 16 : 8)
            width: goal ? 104 : 16
            height: goal ? 32 : 16

            Rectangle {                                                  // the request: a box with its first line
                visible: nd.goal
                anchors.fill: parent
                radius: Math.min(Theme.radius, 8)
                color: Theme.bgRaised
                border.width: 1
                border.color: Theme.line
                Text {
                    anchors.fill: parent; anchors.margins: 4
                    text: nd.modelData.title
                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight; wrapMode: Text.Wrap; maximumLineCount: 2
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
            }
            Rectangle {                                                  // the glow round the task in hand
                visible: nd.hot
                anchors.centerIn: parent
                width: 26; height: 26; radius: 13
                color: "transparent"
                border.width: 1
                border.color: Theme.accent
                SequentialAnimation on opacity {
                    running: nd.hot; loops: Animation.Infinite
                    NumberAnimation { from: 0.7; to: 0.15; duration: 900 }
                    NumberAnimation { from: 0.15; to: 0.7; duration: 900 }
                }
            }
            Rectangle {
                visible: !nd.goal
                anchors.centerIn: parent
                width: nd.hot ? 16 : 13; height: width; radius: width / 2
                color: nd.modelData.state === "done" ? Theme.fgDim : nd.modelData.state === "doing" ? Theme.accent : "transparent"
                border.width: nd.modelData.state === "todo" || nd.modelData.state === "dropped" ? 1 : 0
                border.color: Theme.fgFaint
                Rectangle {                                              // dropped: crossed out
                    visible: nd.modelData.state === "dropped"
                    anchors.centerIn: parent
                    width: parent.width + 4; height: 1; rotation: -45
                    color: Theme.fgFaint
                }
            }
            Text {
                visible: !nd.goal
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.bottom
                anchors.topMargin: 4
                width: root.labelW
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: 2
                text: nd.modelData.title
                color: nd.hot ? Theme.fg : nd.modelData.state === "todo" || nd.modelData.state === "dropped" ? Theme.fgFaint : Theme.fgDim
                font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                font.strikeout: nd.modelData.state === "dropped"
                elide: Text.ElideRight
            }
        }
    }

    // ------------------------------------------------------------------ the tools of the task in hand
    Repeater {
        model: root.active ? root.satellites : []
        Rectangle {
            id: sat
            required property var modelData
            required property int index
            readonly property real angle: -Math.PI / 2 + index * 2 * Math.PI / Math.max(1, root.satellites.length)
            x: root.px(root.active) + 34 * Math.cos(angle) - width / 2
            y: root.py(root.active) + 34 * Math.sin(angle) - height / 2
            width: 9; height: 9; radius: 4.5
            color: root.stateColor(modelData.state)
            MouseArea { id: satMouse; anchors.fill: parent; hoverEnabled: true }
            Rectangle {
                visible: satMouse.containsMouse
                x: 12; y: -4
                z: 10
                width: tip.implicitWidth + 10; height: tip.implicitHeight + 6
                color: Theme.bgRaised; border.width: 1; border.color: Theme.line
                radius: Math.min(Theme.radius, 4)
                Text {
                    id: tip
                    anchors.centerIn: parent
                    text: sat.modelData.name + (sat.modelData.summary ? " · " + sat.modelData.summary : "") + " · " + sat.modelData.state
                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                }
            }
        }
    }

    Text {
        visible: root.nodes.length === 0
        anchors.centerIn: parent
        text: "Its tasks appear here as it plans them."
        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
    }
}
