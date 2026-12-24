// Clock.qml — DOS-font clock; click opens the calendar.
import QtQuick
import Quickshell
import qs.config
import qs.components

Item {
    id: root
    readonly property date now: sourceClock.date
    // A quoted 's' is literal in Qt date formats. The other clock in the
    // layout (centre vs edge) stays asleep until it actually becomes visible.
    readonly property bool seconds: /[sz]/.test((Config.clockFormat + " " + Config.clockDateFormat).replace(/'[^']*'/g, ""))
    property bool active: false
    property real availableHeight: parent ? parent.height : Config.barHeight
    // on a side bar (Bar.qml `rail`): narrow, the hour over the minutes; wide, the time and beside it the day
    property var rail: null
    readonly property bool half: /[aA][pP]?/.test(Config.clockFormat.replace(/'[^']*'/g, ""))
    signal clicked()
    readonly property string dateText: Config.clockDateFormat !== "" ? Qt.formatDateTime(root.now, Config.clockDateFormat) : ""
    implicitWidth: rail ? rail.room : Math.max(time.implicitWidth, date.implicitWidth) + (Theme.tonal ? 24 : 16)
    implicitHeight: rail ? (rail.wide ? Theme.px(52) : railHours.implicitHeight + 10) : Math.max(20, availableHeight)
    readonly property int timeSize: Theme.aeroBar && dateText !== "" ? Math.max(11, Math.min(13, Math.floor(availableHeight * 0.3)))
        : dateText !== ""
        ? Math.max(10, Math.floor(availableHeight * 0.43))
        : Math.max(11, Math.floor(availableHeight * 0.56))
    readonly property int dateSize: Theme.aeroBar ? timeSize : Math.max(8, Math.floor(availableHeight * 0.22))

    SystemClock {
        id: sourceClock
        enabled: root.visible
        precision: root.seconds ? SystemClock.Seconds : SystemClock.Minutes
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: Theme.tonal ? Math.max(0, (parent.height - 38) / 2) : 0
        radius: Theme.tonal ? 12 : 0
        color: Theme.tonal ? (root.active ? Theme.accentSoft : mouse.containsMouse ? Theme.hoverLayer : "transparent")
            : root.active ? Theme.accent : (mouse.containsMouse ? (Theme.aeroBar ? Qt.alpha(Config.aeroGlowTint, 0.22) : Theme.bgRaised) : "transparent")
    }


    MotifBevel { visible: Theme.keyBar; anchors.fill: parent; anchors.topMargin: 3; anchors.bottomMargin: 3; sunken: true; thickness: 1; base: Theme.bgAlt }

    readonly property color railInk: root.active && !Theme.tonal ? Theme.onAccent : root.active ? Theme.accent : Theme.barInk
    readonly property color railDim: root.active && !Theme.tonal ? Theme.onAccent : Theme.aeroBar ? Theme.barInk : Theme.barDim
    component Digits: Text { textFormat: Text.PlainText; color: root.railInk; font.family: Theme.fontDisplay; font.features: ({ "tnum": 1 }); font.weight: Theme.tonal ? Font.DemiBold : Font.Normal }
    Column {
        id: railHours
        visible: !!root.rail && !root.rail.wide
        anchors.centerIn: parent
        spacing: -2
        Digits { anchors.horizontalCenter: parent.horizontalCenter; text: Qt.formatDateTime(root.now, root.half ? "h AP" : "HH").split(" ")[0]; font.pixelSize: root.rail ? Math.min(26, Math.floor(root.rail.room * 0.5)) : 12 }
        Digits { anchors.horizontalCenter: parent.horizontalCenter; text: Qt.formatDateTime(root.now, "mm"); font.pixelSize: root.rail ? Math.min(26, Math.floor(root.rail.room * 0.5)) : 12 }
        Digits { visible: root.half; anchors.horizontalCenter: parent.horizontalCenter; text: Qt.formatDateTime(root.now, "AP"); font.family: Theme.font; font.pixelSize: Theme.fontSmall; color: root.railDim }
    }
    Digits {
        visible: !!root.rail && root.rail.wide
        anchors.left: parent.left; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter
        text: Qt.formatDateTime(root.now, Config.clockFormat.replace(/^dddd? ?d? ?MMMM? ?/, ""))
        font.pixelSize: Theme.px(root.half || root.seconds ? 22 : 30)
    }
    Column {
        visible: !!root.rail && root.rail.wide
        anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
        Repeater {
            model: ["ddd", "d MMM"]
            Text { required property string modelData; anchors.right: parent.right; textFormat: Text.PlainText; text: Qt.formatDateTime(root.now, modelData); color: root.railDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall + 1 }
        }
    }
    Column {
        visible: !root.rail
        anchors.centerIn: parent
        spacing: 0
        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            id: time
            anchors.horizontalCenter: parent.horizontalCenter
            textFormat: Text.PlainText
            text: Qt.formatDateTime(root.now, Config.clockFormat)
            color: Theme.tonal ? (root.active ? Theme.accent : Theme.barInk) : root.active ? Theme.onAccent : Theme.barInk
            font.family: Theme.fontDisplay
            font.pixelSize: root.timeSize
            font.weight: Theme.tonal ? Font.DemiBold : Font.Normal
        }
        Text {
            id: date
            anchors.horizontalCenter: parent.horizontalCenter
            visible: root.dateText !== ""
            textFormat: Text.PlainText
            text: root.dateText
            color: Theme.tonal ? Theme.barDim : root.active ? Theme.onAccent : Theme.aeroBar ? Theme.barInk : Theme.barDim
            font.family: Theme.font
            font.pixelSize: root.dateSize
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
