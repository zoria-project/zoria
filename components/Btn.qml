// Btn.qml — terminal-style button. Hover/active = inverted colors.
// confirm: first click arms ("CONFIRM?"), second click within 3 s executes.
import QtQuick
import Quickshell
import qs.config

Rectangle {
    id: root

    property string label: ""
    property bool active: false
    property bool danger: false
    property bool confirm: false
    property string confirmLabel: "CONFIRM?"
    property bool flat: false
    property bool rounded: false
    property bool quiet: false
    property int fontSize: Theme.fontSmall
    property int labelPadding: 6
    property bool armed: false
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: armed ? confirmLabel : label
    Accessible.onPressAction: activate()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (!event.isAutoRepeat) activate()
            event.accepted = true
        }
    }
    readonly property bool hot: enabled && (mouse.containsMouse || activeFocus || active || armed)
    readonly property bool bevel: Config.surfaceStyle === "bevel"
    readonly property bool glass: Config.surfaceStyle === "glass"
    readonly property bool aero: glass && Config.barStyle === "taskbar"
    // the tonal language (STANDARD): a soft filled pill; hover tints it, ON fills it with the accent's container
    readonly property bool tonal: Theme.tonal && !bevel && !aero

    signal clicked()

    function activate() {
        if (!enabled) return
        if (confirm && !armed) { armed = true; disarm.restart(); return }
        armed = false
        clicked()
    }

    implicitWidth: label_.implicitWidth + 14
    implicitHeight: label_.implicitHeight + (tonal ? 14 : glass ? 12 : bevel ? 10 : 6)
    radius: tonal ? height / 2 : bevel || Config.surfaceStyle === "slab" ? 0 : rounded ? height / 2 : Math.min(Theme.radius, height / 2)
    color: tonal ? (armed || (danger && mouse.containsMouse) ? Theme.criticalSoft
                    : active ? (mouse.containsMouse ? Qt.tint(Theme.accentSoft, Theme.hoverLayer) : Theme.accentSoft)
                    : mouse.pressed ? Theme.pressLayer
                    : mouse.containsMouse || activeFocus ? Theme.alpha(Theme.fg, flat ? 0.08 : 0.12)
                    : flat ? "transparent" : Theme.alpha(Theme.fg, 0.06))
        : Config.liveGreen && active && !mouse.containsMouse ? Theme.live       // alive: gaslamp green
        : bevel ? (active || mouse.pressed ? Qt.darker(Theme.bgRaised, 1.12) : Theme.bgRaised)
        : aero ? (Theme.lightInk ? (hot ? Qt.tint(Theme.bgRaised, Theme.alpha(Theme.accent, 0.35)) : Theme.bgRaised)   // dark glass
                         : (hot ? "#d6ecfa" : "#e9edf1"))
        : hot ? (armed || (danger && mouse.containsMouse) ? Theme.critical : Theme.accent)
        : (quiet || bevel || glass ? Theme.bgRaised : "transparent")
    border.width: flat || quiet || tonal ? 0 : 1
    border.color: Config.liveGreen && active && !hot ? Theme.live : danger ? Theme.critical : (enabled ? Theme.line : Theme.fgFaint)
    opacity: enabled ? 1.0 : 0.45

    Rectangle {
        visible: root.glass && !root.hot
        anchors.fill: parent; anchors.margins: 1; radius: root.radius
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha(Theme.fg, 0.12) }
            GradientStop { position: 1; color: "transparent" }
        }
    }
    MotifBevel { visible: root.bevel; anchors.fill: parent; sunken: mouse.pressed || root.active; base: root.color }

    Rectangle {
        visible: root.aero
        anchors.fill: parent
        anchors.margins: 1
        radius: root.radius
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha("white", root.aero ? (Theme.lightInk ? 0.16 : 0.6) : 0.14) }
            GradientStop { position: 0.48; color: "transparent" }
            GradientStop { position: 1; color: Qt.alpha(Config.aeroGlowTint, 0.16) }
        }
    }

    Text {
        id: label_
        anchors.centerIn: parent
        width: Math.max(0, parent.width - 2 * root.labelPadding)
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        text: Theme.say(root.armed ? root.confirmLabel : root.label)
        color: root.tonal ? (root.armed || (root.danger && mouse.containsMouse) ? Theme.critical : root.active ? Theme.accent : Theme.fg)
            : root.bevel || root.aero ? (root.danger ? Theme.critical : Theme.fg)
            : root.hot ? Theme.onAccent : (root.danger ? Theme.critical : Theme.fg)
        font.family: Theme.font
        font.pixelSize: root.fontSize
        font.weight: root.tonal ? Font.Medium : (!root.bevel && !root.aero ? Font.Bold : Font.Normal)
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onPressed: root.forceActiveFocus(Qt.MouseFocusReason)
        onClicked: root.activate()
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: Math.max(0, root.radius - 2)
        color: "transparent"
        border.width: 1
        border.color: root.hot && !root.tonal ? Theme.onAccent : Theme.accent
        visible: root.activeFocus
    }

    Timer { id: disarm; interval: 3000; onTriggered: root.armed = false }
}
