// Island.qml — one group of the bar on a soft rounded island of its own (Config.barIslands, STANDARD): the eye reads the
// bar as a few chunks (where I am, what is running, how the machine is) instead of one long line of equal things.
// Without islands it is only a row with the bar's own spacing, so the bar lays its children out exactly as before.
// On a side bar (ROADMAP 7.2) its children stand in a column. A child that names itself (`chip`) can be put in another
// place: `order` lists those names (the status island: Config.barStatusOrder), and children that name nothing (the
// separators) stay only in the default order, where they know their neighbours.
import QtQuick
import QtQuick.Layouts
import qs.config

Item {
    id: root
    default property alias content: row.data
    property bool shown: true                      // whether anything inside is visible (the caller knows; a layout cannot)
    property bool tinted: true                     // its own soft tint (not when the bar draws each group as a floating piece)
    property bool vertical: false
    property var rail: null                        // a side bar's grid (Bar.qml `rail`): its children stand in cells, not one under another
    property var order: []
    property var taken: []                         // named children that stand elsewhere on the bar (Edit Desktop): the bar holds them
    readonly property bool on: Config.barIslands
    readonly property int pad: on ? 5 : 0
    visible: shown
    implicitWidth: vertical ? row.implicitWidth : row.implicitWidth + 2 * pad
    implicitHeight: vertical ? row.implicitHeight + 2 * pad : row.implicitHeight
    Layout.fillHeight: !vertical
    Layout.fillWidth: vertical
    Layout.columnSpan: rail ? rail.cells : 1
    Layout.leftMargin: on && !vertical ? 3 : 0
    Layout.rightMargin: on && !vertical ? 3 : 0
    Layout.topMargin: on && vertical ? 3 : 0
    Layout.bottomMargin: on && vertical ? 3 : 0

    Rectangle {
        visible: root.on && root.tinted
        anchors.verticalCenter: parent.verticalCenter
        anchors.horizontalCenter: parent.horizontalCenter
        width: root.rail ? parent.width : root.vertical ? Math.min(parent.width - 8, 38) : parent.width
        height: root.vertical ? parent.height : Math.min(parent.height - 8, 38)
        // soft and round on a tonal look (STANDARD); on a hard-edged one (GHOST, square corners) a plain box in its line
        // colour, as the soft tint alone did not show on its near-black bar
        radius: Theme.tonal || Theme.radius >= 6 ? (root.rail ? 12 : (root.vertical ? width : height) / 2) : Theme.radius
        color: Theme.alpha(Theme.fg, Theme.tonal ? 0.055 : 0.09)
        border.width: 1
        border.color: Theme.tonal ? Theme.alpha(Theme.fg, 0.04) : Theme.line
    }
    GridLayout {
        id: row
        x: root.vertical ? 0 : root.pad
        y: root.vertical ? root.pad : 0
        flow: root.vertical && !root.rail ? GridLayout.TopToBottom : GridLayout.LeftToRight
        columns: root.rail ? root.rail.cells : -1
        width: root.vertical ? parent.width : implicitWidth
        height: root.vertical ? implicitHeight : parent.height
        columnSpacing: 2
        rowSpacing: 2

        // the children in `order` (ROADMAP 7.2): made once, then reparented in the order asked for
        property var original: []
        readonly property bool defaultOrder: {
            const named = original.filter(c => c.chip !== undefined).map(c => c.chip)
            return root.taken.length === 0 && JSON.stringify(root.wanted(named)) === JSON.stringify(named)
        }
        function arrange() {
            if (!original.length) original = Array.from(children)
            const named = original.filter(c => c.chip !== undefined).map(c => c.chip)
            const want = root.wanted(named)
            const all = JSON.stringify(want) === JSON.stringify(named) ? original
                : want.map(n => original.find(c => c.chip === n)).concat(original.filter(c => c.chip === undefined))
            const placed = all.filter(c => c.chip === undefined || root.taken.indexOf(c.chip) < 0)
            for (const item of placed) { item.parent = null; item.parent = row }
        }
        Component.onCompleted: arrange()
    }
    // the names in `order` that are here, each once; a name left out of it keeps its default place
    function wanted(named) {
        const want = (Array.isArray(order) ? order : []).filter((n, i, all) => named.indexOf(n) >= 0 && all.indexOf(n) === i)
        named.forEach((n, i) => { if (want.indexOf(n) < 0) want.splice(Math.min(i, want.length), 0, n) })
        return want
    }
    readonly property bool defaultOrder: row.defaultOrder
    readonly property Item box: row
    // down a side bar's column each child stands in the middle; across it each keeps its own alignment
    property var baseAligns: null
    onVerticalChanged: align(vertical)
    Component.onCompleted: if (vertical) align(true)
    function align(down) {
        if (!row.original.length) row.arrange()
        if (down && !baseAligns) baseAligns = row.original.map(item => item.Layout.alignment)
        if (baseAligns) row.original.forEach((item, k) => { item.Layout.alignment = down ? Qt.AlignHCenter : baseAligns[k] })
    }
    onOrderChanged: if (row.original.length) row.arrange()
    onTakenChanged: if (row.original.length) row.arrange()
    function named(chip) { if (!row.original.length) row.arrange(); return row.original.find(c => c.chip === chip) || null }
}
