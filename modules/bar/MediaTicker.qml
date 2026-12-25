// MediaTicker.qml — current track on the bar with a live mini spectrum.
// Click = media popup, middle click = play/pause.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Item {
    id: root
    signal clicked()
    property int titleLimit: 300
    property var rail: null                      // on a side bar (Bar.qml `rail`): narrow, its sign alone; wide, the title beside it
    Layout.columnSpan: rail ? rail.cells : 1
    visible: Media.hasPlayer && Media.label !== "" && Config.barHas("media")
    implicitWidth: rail ? (visible ? rail.room : 0) : visible ? Math.min(420, row.implicitWidth + 14) : 0
    implicitHeight: 30

    Rectangle {
        anchors.fill: parent
        radius: Theme.tonal ? height / 2 : Math.min(Theme.hl, height / 2)
        color: Theme.tonal ? (mouse.containsMouse ? Theme.hoverLayer : Theme.alpha(Theme.fg, 0.04))
            : mouse.containsMouse ? (Theme.aeroBar ? Qt.alpha(Config.aeroGlowTint, 0.22) : Theme.bgRaised) : "transparent"
    }

    Row {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        x: root.rail && !root.rail.wide ? Math.round((parent.width - width) / 2) : 7
        spacing: 7

        SpectrumBars {
            visible: !root.rail && Config.mediaSpectrumPosition === "before" && Cava.active && Cava.values.length > 0
            width: 64
            height: 22
            bars: 16
            gain: 1.4
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            visible: !!root.rail || !(Cava.active && Cava.values.length > 0)
            text: Media.playing ? Theme.gPlay : Theme.gPause
            color: Theme.barInk
            font.family: Theme.font
            font.pixelSize: 14
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            visible: !root.rail || root.rail.wide
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            width: Math.min(implicitWidth, root.titleLimit)
            textFormat: Text.PlainText
            text: Array.from(Media.label).length > Config.mediaTitleLimit ? Array.from(Media.label).slice(0, Config.mediaTitleLimit - 1).join("") + "…" : Media.label
            elide: Text.ElideRight
            color: Media.playing ? Theme.barInk : Theme.barDim
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            anchors.verticalCenter: parent.verticalCenter
        }
        SpectrumBars {
            visible: !root.rail && Config.mediaSpectrumPosition === "after" && Cava.active && Cava.values.length > 0
            width: 64; height: 22; bars: 16; gain: 1.4
            anchors.verticalCenter: parent.verticalCenter
        }

    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
        onContainsMouseChanged: Ui.middleHover(mouse, containsMouse, () => Media.toggle())   // the compositor has the button
        cursorShape: Qt.PointingHandCursor
        onClicked: ev => {
            if (ev.button === Qt.MiddleButton) Media.toggle()
            else root.clicked()
        }
    }
}
