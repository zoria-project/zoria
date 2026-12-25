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
    property bool keyFocused: false
    activeFocusOnTab: true
    onActiveFocusChanged: if (!activeFocus) keyFocused = false
    Accessible.role: Accessible.Button
    Accessible.name: armed ? confirmLabel : label
    Accessible.onPressAction: activate()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
            keyFocused = true
            return
        }
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            keyFocused = true
            if (!event.isAutoRepeat) activate()
            event.accepted = true
        }
    }
    // held, or just let go: a quick click is over before the pressed look could be seen, so it stays a moment
    property bool justPressed: false
    readonly property bool down: enabled && ((mouse.pressed && mouse.containsMouse) || justPressed)
    readonly property bool hot: enabled && (mouse.containsMouse || (activeFocus && keyFocused) || active || armed)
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
        justPressed = true
        letGo.restart()
        clicked()
    }

    implicitWidth: label_.implicitWidth + 14
    implicitHeight: label_.implicitHeight + (tonal ? 14 : glass ? 12 : bevel ? 10 : 6)
    radius: tonal ? height / 2 : bevel || Config.surfaceStyle === "slab" ? 0 : rounded ? height / 2 : Math.min(Theme.radius, height / 2)
    scale: down && !bevel ? 0.96 : 1.0
    Behavior on scale { NumberAnimation { duration: 70; easing.type: Easing.OutQuad } }
    color: tonal ? (armed || (danger && mouse.containsMouse) ? Theme.criticalSoft
                    : active ? (down ? Qt.darker(Theme.accentSoft, 1.15) : mouse.containsMouse ? Qt.tint(Theme.accentSoft, Theme.hoverLayer) : Theme.accentSoft)
                    : down ? Theme.pressLayer
                    : mouse.containsMouse || (activeFocus && keyFocused) ? Theme.alpha(Theme.fg, flat ? 0.08 : 0.12)
                    : flat ? "transparent" : Theme.alpha(Theme.fg, 0.06))
        : armed && (bevel || aero) ? Theme.critical
        : Config.liveGreen && active && !mouse.containsMouse ? Theme.live       // alive: gaslamp green
        : bevel ? (active || down ? Qt.darker(Theme.bgRaised, 1.14) : Theme.bgRaised)
        : aero ? (Theme.lightInk ? (down ? Qt.tint(Theme.bgRaised, Theme.alpha(Theme.accent, 0.55)) : hot ? Qt.tint(Theme.bgRaised, Theme.alpha(Theme.accent, 0.35)) : Theme.bgRaised)   // dark glass
                         : (down ? Theme.glassHue(0.77, 0.843) : hot ? Theme.glassHue(0.78, 0.91) : "#e9edf1"))
        : down ? Qt.darker(armed || danger ? Theme.critical : Theme.accent, 1.22)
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
    MotifBevel { visible: root.bevel; anchors.fill: parent; sunken: root.down || root.active; base: root.color }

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
        anchors.verticalCenterOffset: root.down && root.bevel ? 1 : 0
        width: Math.max(0, parent.width - 2 * root.labelPadding)
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
        text: Theme.say(root.armed ? root.confirmLabel : root.label)
        color: root.tonal ? (root.armed || (root.danger && mouse.containsMouse) ? Theme.critical : root.active ? Theme.accent : Theme.fg)
            : root.armed && (root.bevel || root.aero) ? Theme.onCritical
            : Config.liveGreen && root.active && !mouse.containsMouse ? "#101214"
            : root.bevel || root.aero ? (root.danger ? Theme.critical : Theme.fg)
            : root.hot || root.down ? Theme.onAccent : (root.danger ? Theme.critical : Theme.fg)
        font.family: Theme.font
        font.pixelSize: root.fontSize
        font.weight: root.tonal ? Font.Medium : (!root.bevel && !root.aero ? Font.Bold : Font.Normal)
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onPressed: {
            root.keyFocused = false
            root.forceActiveFocus(Qt.MouseFocusReason)
        }
        onReleased: ev => {
            if (containsMouse && ev.button === Qt.LeftButton)
                root.activate()
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: Math.max(0, root.radius - 2)
        color: "transparent"
        border.width: 1
        border.color: root.hot && !root.tonal ? Theme.onAccent : Theme.accent
        visible: root.activeFocus && root.keyFocused
    }

    Timer { id: disarm; interval: 3000; onTriggered: root.armed = false }
    Timer { id: letGo; interval: 130; onTriggered: root.justPressed = false }
}
