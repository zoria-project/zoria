import QtQuick
import qs.config

// Four solid shadow edges are the Motif primitive. `sunken` reverses them
// for pressed controls and wells; colours are derived from the actual base.
Item {
    id: root
    property bool sunken: false
    property int thickness: Config.bevelDepth
    property color base: Theme.bgRaised
    // the preset names its two edge colours (PRESETS 12.5, 13.5, 14.5); without them they are derived from the base
    readonly property color topShadow: Theme.bevelLight.a > 0 ? Theme.bevelLight : Qt.lighter(base, 1.42)
    readonly property color bottomShadow: Theme.bevelDark.a > 0 ? Theme.bevelDark : Qt.darker(base, 1.72)
    readonly property color topColor: sunken ? bottomShadow : topShadow
    readonly property color bottomColor: sunken ? topShadow : bottomShadow

    Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.right: parent.right; height: root.thickness; color: root.topColor }
    Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: root.thickness; color: root.topColor }
    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: root.thickness; color: root.bottomColor }
    Rectangle { anchors.top: parent.top; anchors.right: parent.right; anchors.bottom: parent.bottom; width: root.thickness; color: root.bottomColor }
}
