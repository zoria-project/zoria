// NoxFiles.qml — the files NOX touched, as a tree (PRESETS D40): folders from the paths of its `file` events, relative to
// the folder it works in. A file it only read is dim with a hollow mark, one it searched or listed has a dot, one it
// changed is bright with a solid mark and the lines it added and took away. The one it touched last is underlined.
// A folder it listed or searched has the dot on its own row.
import QtQuick
import Quickshell
import qs.config
import qs.services

Item {
    id: root
    clip: true

    // the rows: folders and files in order, each with its branch drawing ("├─", "└─", "│ ")
    readonly property var rows: {
        const tree = { dirs: {}, files: [] }
        for (const f of Nox.files) {
            const parts = f.path.split("/").filter(p => p !== "" && p !== ".")
            let node = tree
            for (let i = 0; i < parts.length - 1; i++) node = (node.dirs[parts[i]] = node.dirs[parts[i]] || { dirs: {}, files: [] })
            node.files.push(Object.assign({ name: parts[parts.length - 1] || f.path }, f))
        }
        // a folder it listed or searched is its folder row, marked, not a second row of its own (only "ls" says it is a
        // folder when nothing inside it was touched)
        function fold(node) {
            node.files = node.files.filter(f => {
                if (node.dirs[f.name]) { node.dirs[f.name].f = f; return false }
                if (f.ops.ls && Object.keys(f.ops).length === 1) { node.dirs[f.name] = { dirs: {}, files: [], f: f }; return false }
                return true
            })
            for (const k in node.dirs) fold(node.dirs[k])
        }
        fold(tree)
        const out = []
        function walk(node, prefix) {
            const names = Object.keys(node.dirs).sort()
            const items = names.map(n => ({ dir: true, name: n, node: node.dirs[n] })).concat(node.files.slice().sort((a, b) => a.name.localeCompare(b.name)).map(f => ({ dir: false, f: f })))
            items.forEach((it, i) => {
                const last = i === items.length - 1
                if (it.dir) {
                    out.push({ dir: true, name: it.name + "/", branch: prefix + (last ? "└─ " : "├─ "), f: it.node.f || null })
                    walk(it.node, prefix + (last ? "   " : "│  "))
                } else out.push({ dir: false, name: it.f.name, branch: prefix + (last ? "└─ " : "├─ "), f: it.f })
            })
        }
        walk(tree, "")
        return out
    }
    readonly property string lastPath: Nox.files.length ? Nox.files[Nox.files.length - 1].path : ""
    function changed(f) { return !!(f.ops.edit || f.ops.write) }

    Flickable {
        anchors.fill: parent
        contentHeight: col.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: col
            width: parent.width
            Text {
                visible: Nox.workspace !== ""
                text: Nox.workspace.replace(Quickshell.env("HOME") || "\u0000", "~") + "/"
                color: Theme.fgFaint; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall
                elide: Text.ElideLeft; width: parent.width
            }
            Repeater {
                model: root.rows
                Row {
                    id: row
                    required property var modelData
                    readonly property bool edited: !modelData.dir && root.changed(modelData.f)
                    readonly property bool marked: !!modelData.f
                    spacing: 6
                    height: 18
                    Text {
                        text: row.modelData.branch + row.modelData.name
                        color: row.modelData.dir ? Theme.fgFaint : row.edited ? Theme.fg : Theme.fgDim
                        font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall
                        font.underline: row.marked && row.modelData.f.path === root.lastPath
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Rectangle {                                          // read: hollow; searched or listed: a dot; changed: solid
                        visible: row.marked
                        anchors.verticalCenter: parent.verticalCenter
                        readonly property bool looked: row.marked && !row.edited && !row.modelData.f.ops.read
                        width: looked ? 5 : 9; height: width; radius: width / 2
                        color: row.edited ? Theme.accent : looked ? Theme.fgFaint : "transparent"
                        border.width: row.edited || looked ? 0 : 1
                        border.color: Theme.fgDim
                    }
                    Text {
                        visible: row.edited && (row.modelData.f.added > 0 || row.modelData.f.removed > 0)
                        anchors.verticalCenter: parent.verticalCenter
                        text: "+" + (row.edited ? row.modelData.f.added : 0) + " −" + (row.edited ? row.modelData.f.removed : 0)
                        color: Theme.accent; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall - 1
                    }
                }
            }
        }
    }
    Text {
        visible: root.rows.length === 0
        anchors.centerIn: parent
        text: "The files it reads and changes grow here."
        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
    }
}
