// BarButton.qml — square bar button (Nerd Font glyph and/or text).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.components

Rectangle {
    id: root
    property string glyph: ""
    property bool dot: false                 // a round dot in the critical red in place of the glyph (ATTACHE's launcher)
    property string text: ""
    property string plate: ""                // a tarot drawing in place of the glyph (ArcanaPlate.qml)
    property bool active: false
    property int badge: 0
    property bool orb: false
    property bool prominent: false      // tonal: always in the accent's container (the start button)
    // on a side bar (Bar.qml `rail`): a picture instead of the word, and where it takes the whole width a word beside it
    property var rail: null
    property int cells: 1
    property string railGlyph: ""
    property string railText: ""
    readonly property string sign: rail && railGlyph !== "" ? railGlyph : glyph
    readonly property string word: rail ? (rail.wide ? railText : "") : text
    Layout.columnSpan: rail ? cells : 1
    Layout.preferredWidth: rail ? rail.width(cells) : -1
    signal clicked()

    readonly property bool tonal: Theme.tonal && !orb
    readonly property bool hot: mouse.containsMouse || active
    readonly property bool keycap: dot && !tonal && !orb
    readonly property bool raisedKey: Theme.keyBar && !orb         // the bevelled taskbar: every bar button is a raised key
    implicitWidth: rail ? rail.width(cells) : orb ? implicitHeight : Math.max(implicitHeight, content.implicitWidth + (tonal ? 20 : keycap ? 22 : 14))
    implicitHeight: orb ? Math.max(24, Math.min(38, Config.barHeight - 4)) : tonal ? Theme.px(34) : keycap ? Math.max(Theme.px(28), Config.barHeight - 8) : Theme.px(30)
    radius: orb ? (rail ? 4 : width / 2) : tonal && rail ? Math.min(10, height / 2) : tonal ? (prominent ? Theme.soft(Math.min(12, height / 2)) : height / 2) : keycap || raisedKey ? 0 : Math.min(Theme.hl, height / 2)
    color: tonal ? (prominent ? (mouse.pressed ? Qt.tint(Theme.accentSoft, Theme.pressLayer) : hot ? Qt.alpha(Theme.accent, 0.3) : Theme.accentSoft)
                    : active ? Theme.accentSoft : mouse.pressed ? Theme.pressLayer : mouse.containsMouse ? Theme.hoverLayer : "transparent")
        : keycap ? (mouse.pressed ? Theme.bg : hot ? Theme.accent : Theme.bgRaised)
        : raisedKey ? (mouse.pressed || active ? Qt.darker(Theme.bgRaised, 1.06) : Theme.bgRaised)
        : hot ? Theme.accent : (orb ? Qt.alpha(Config.aeroGlowTint, 0.3) : "transparent")
    Behavior on color { enabled: root.tonal; ColorAnimation { duration: 120 } }
    border.width: orb || keycap ? 1 : 0
    border.color: orb ? Qt.alpha("white", 0.75) : keycap ? (hot ? Qt.lighter(Theme.accent, 1.35) : Theme.line) : "transparent"

    MotifBevel { visible: root.raisedKey; anchors.fill: parent; sunken: mouse.pressed || root.active; base: root.color }

    // Retro workstation keycap bevel + classic blue top accent bar when resting (ATTACHE)
    Item {
        visible: root.keycap
        anchors.fill: parent; anchors.margins: 1
        Rectangle {
            anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
            height: root.hot ? 1 : 2
            color: mouse.pressed ? Theme.bevelDark : root.hot ? Qt.lighter(Theme.accent, 1.45) : Theme.accent
        }
        Rectangle {
            anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.left: parent.left
            width: 1; color: mouse.pressed ? Theme.bevelDark : Theme.bevelLight
        }
        Rectangle {
            anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
            height: 1; color: mouse.pressed ? Theme.bevelLight : Theme.bevelDark
        }
        Rectangle {
            anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right
            width: 1; color: mouse.pressed ? Theme.bevelLight : Theme.bevelDark
        }
    }

    Rectangle {
        visible: root.orb
        anchors.fill: parent; anchors.margins: 3; radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha("white", 0.78) }
            GradientStop { position: 0.43; color: Config.aeroGlowTint }
            GradientStop { position: 1; color: Qt.darker(Config.aeroGlowTint, 1.8) }
        }
    }

    Row {
        id: content
        anchors.verticalCenter: parent.verticalCenter
        readonly property bool aside: !!root.rail && root.word !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: aside ? 8 - Math.round((parent.width - width) / 2) : 0       // from the left; no second anchor, it would fix the width
        anchors.verticalCenterOffset: root.keycap && mouse.pressed ? 1 : 0
        spacing: root.keycap ? 7 : aside ? 9 : 6
        // Textured domed red pointing-stick cap
        Rectangle {
            visible: root.dot
            width: Theme.px(14); height: Theme.px(14); radius: width / 2
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.critical
            border.width: 1; border.color: Qt.darker(Theme.critical, 1.8)
            Rectangle {
                x: 2; y: 1; width: parent.width - 5; height: Math.max(2, Math.round(parent.height * 0.35)); radius: height / 2
                color: Qt.alpha("#ffffff", 0.28)
            }
            Grid {
                anchors.centerIn: parent
                columns: 3; spacing: 2
                Repeater {
                    model: 9
                    Rectangle { width: 1; height: 1; color: index % 2 === 0 ? Qt.darker(Theme.critical, 1.55) : Qt.lighter(Theme.critical, 1.35) }
                }
            }
        }
        Loader {
            active: root.plate !== ""
            visible: active
            anchors.verticalCenter: parent.verticalCenter
            sourceComponent: ArcanaPlate { card: root.plate; width: Theme.px(26); height: width }
        }
        Text {
            visible: root.sign !== "" && !root.dot && root.plate === ""
            textFormat: Text.PlainText
            text: root.sign
            width: content.aside ? 20 : implicitWidth
            horizontalAlignment: Text.AlignHCenter
            color: root.tonal ? (root.prominent || root.active ? Theme.accent : Theme.barInk) : root.raisedKey ? Theme.barInk : root.hot ? Theme.onAccent : Theme.barInk
            font.family: Theme.font
            font.pixelSize: Theme.px(root.raisedKey ? 15 : 18)
            anchors.verticalCenter: parent.verticalCenter
            style: root.orb ? Text.Outline : Text.Normal
            styleColor: root.orb ? Qt.alpha(Theme.bg, 0.65) : "transparent"
        }
        Text {
            visible: root.word !== ""
            textFormat: Text.PlainText
            text: Theme.say(root.word)
            color: root.rail && !root.hot ? (Theme.aeroBar ? Theme.barInk : Theme.barDim) : root.tonal ? (root.prominent || root.active ? Theme.accent : Theme.barInk) : root.raisedKey ? Theme.barInk : root.hot ? Theme.onAccent : Theme.barInk
            font.family: root.keycap ? Theme.terminalFont : Theme.font
            font.pixelSize: root.tonal || root.rail ? Theme.fontNormal : Theme.fontSmall
            font.weight: root.rail ? Font.Normal : root.tonal ? Font.DemiBold : Font.Bold
            font.letterSpacing: root.keycap ? 0.6 : 0
            anchors.verticalCenter: parent.verticalCenter
        }
        // Staggered tri-colour retro workstation badge on the keycap
        Row {
            visible: root.keycap && (!root.rail || root.rail.wide)
            spacing: 1
            anchors.verticalCenter: parent.verticalCenter
            Rectangle { width: 2; height: Theme.px(9); y: 2; color: "#d6261e" }
            Rectangle { width: 2; height: Theme.px(9); y: 1; color: "#239b56" }
            Rectangle { width: 2; height: Theme.px(9); y: 0; color: root.hot ? "#ffffff" : "#2c69d0" }
        }
    }

    Rectangle {
        visible: root.badge > 0
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: root.tonal ? 0 : 2
        width: Math.max(height, badgeText.implicitWidth + 6)
        height: root.tonal ? 15 : 12
        radius: root.tonal ? height / 2 : 0
        color: root.tonal ? Theme.accent : root.hot ? Theme.onAccent : Theme.accent
        Text {
            id: badgeText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: root.badge > 99 ? "99" : root.badge
            color: root.tonal ? Theme.onAccent : root.hot ? Theme.accent : Theme.onAccent
            font.family: Theme.font
            font.pixelSize: root.tonal ? 10 : 9
            font.bold: true
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
