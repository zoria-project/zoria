// Chip.qml — terminal-style indicator "LABEL value". Active = inverted (its dropdown is open).
// Under the tonal language (STANDARD) it is a pill: hover tints it, an open dropdown fills it with the accent's container,
// and the glyph carries the state (barLabelStyle "icons"): the value is shown only where it is news.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    property string label: ""
    property string glyph: ""
    property string value: ""
    property bool alert: false
    property bool interactive: false
    property bool active: false
    signal clicked()
    signal middleClicked()
    signal wheel(int delta)

    readonly property bool tonal: Theme.tonal
    readonly property bool slabWell: !tonal && Config.surfaceStyle === "slab" && Config.statusLeds
    readonly property bool bare: tonal && root.value === "" && root.glyph !== ""     // a glyph alone: a round button
    // the glass taskbar's notification area: an indicator is its picture alone (its value is in the popup it opens),
    // and under the pointer it lights as a small glass box with a light edge
    readonly property bool glassTray: Theme.aeroBar && root.glyph !== ""
    implicitWidth: bare ? implicitHeight : glassTray ? 26 : row.implicitWidth + (tonal ? 18 : 12)
    implicitHeight: tonal ? Theme.px(32) : Theme.px(30)

    Rectangle {
        anchors.fill: parent
        anchors.topMargin: root.tonal ? Math.max(0, (parent.height - Theme.px(32)) / 2) : root.slabWell ? 2 : 0
        anchors.bottomMargin: anchors.topMargin
        color: root.tonal ? (root.active ? Theme.accentSoft : root.interactive && mouse.pressed ? Theme.pressLayer
                            : root.interactive && mouse.containsMouse ? Theme.hoverLayer : "transparent")
            : root.glassTray ? (root.active ? Qt.alpha("white", 0.28) : root.interactive && mouse.containsMouse ? Qt.alpha("white", 0.16) : "transparent")
            : root.active ? Theme.accent
            : (root.interactive && mouse.containsMouse ? (Theme.aeroBar ? Qt.alpha(Config.aeroGlowTint, 0.22) : Theme.bgRaised)
            : (Config.barStyle === "frontpanel" || Config.barStyle === "workbench" || root.slabWell ? Theme.bgAlt : "transparent"))
        border.width: root.glassTray ? (root.active || (root.interactive && mouse.containsMouse) ? 1 : 0)
            : !root.tonal && (Config.barStyle === "frontpanel" || Config.barStyle === "workbench" || root.slabWell) ? 1 : 0
        border.color: root.glassTray ? Qt.alpha("white", 0.55) : root.active ? Theme.accent : Theme.lineDim
        radius: root.tonal ? height / 2 : Config.barStyle === "plasma" ? Theme.radius : 0
        Behavior on color { enabled: root.tonal; ColorAnimation { duration: 120 } }
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 5
        Text {
            textFormat: Text.PlainText
            text: root.glyph !== "" ? root.glyph : root.label
            color: root.tonal ? (root.alert ? Theme.critical : root.active ? Theme.accent : Theme.barInk)
                : root.glassTray ? (root.alert ? Qt.lighter(Theme.critical, 1.25) : Theme.barInk) : root.active ? Theme.onAccent : Theme.barDim
            font.family: Theme.font
            font.pixelSize: root.glyph !== "" ? (root.glassTray ? 15 : Theme.fontNormal + (root.tonal ? 4 : 2)) : Theme.fontSmall
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            visible: root.value !== "" && !root.glassTray
            textFormat: Text.PlainText
            text: root.value.length > 18 ? root.value.slice(0, 17) + "…" : root.value
            color: root.tonal ? (root.alert ? Theme.critical : root.active ? Theme.accent : Theme.barInk)
                : root.active ? Theme.onAccent : (root.alert ? Theme.critical : Theme.barInk)
            font.family: Theme.font
            font.pixelSize: Theme.fontNormal
            font.weight: root.tonal ? Font.DemiBold : Font.Bold
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: root.interactive
        enabled: root.interactive
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
        cursorShape: Qt.PointingHandCursor
        onClicked: ev => ev.button === Qt.MiddleButton ? root.middleClicked() : root.clicked()
        onContainsMouseChanged: Ui.middleHover(mouse, containsMouse, () => root.middleClicked())   // the compositor has the button
        onWheel: ev => root.wheel(ev.angleDelta.y)
    }
}
