// WelcomeCell.qml: words on the welcome's grid of letters (modules/help/Welcome.qml): column, row, and nothing between them.
import QtQuick
import qs.config
import qs.components

Txt {
    required property var tui
    property real col: 0
    property real row: 0
    property int cols: 0                           // as wide as so many letters; 0: as long as it is
    x: Math.round(col * tui.cw)
    y: Math.round(row * tui.lh)
    height: tui.lh * Math.max(1, lineCount)
    width: cols > 0 ? cols * tui.cw : implicitWidth
    elide: cols > 0 && wrapMode === Text.NoWrap ? Text.ElideRight : Text.ElideNone
    lineHeight: tui.lh
    lineHeightMode: Text.FixedHeight
    font.family: Theme.terminalFont
    font.pixelSize: tui.px
    font.features: ({ "liga": 0, "calt": 0 })
    color: Theme.fg
}
