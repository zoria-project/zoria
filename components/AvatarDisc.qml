// AvatarDisc.qml — your picture cut to a disc, or your initial on the accent's container when there is none
// (services/Avatar.qml). Drawn on a canvas: no shader, so it shows on every renderer.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    property int size: 44
    property bool interactive: false
    signal clicked()
    implicitWidth: size
    implicitHeight: size

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: Theme.accentSoft
        Text {
            anchors.centerIn: parent
            visible: !face.ready
            text: Avatar.initial
            color: Theme.accent
            font.family: Theme.fontDisplay
            font.pixelSize: Math.round(root.size * 0.45)
            font.weight: Font.DemiBold
        }
    }
    Canvas {
        id: face
        anchors.fill: parent
        property string src: Avatar.source
        property string loaded: ""
        property bool ready: false
        onSrcChanged: {
            ready = false
            if (loaded !== "") unloadImage(loaded)
            loaded = src
            if (src !== "") loadImage(src)
            requestPaint()
        }
        Component.onCompleted: if (src !== "") { loaded = src; loadImage(src) }
        onImageLoaded: { ready = src !== "" && isImageLoaded(src) && !isImageError(src); requestPaint() }
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            if (!ready) return
            ctx.save()
            ctx.beginPath(); ctx.arc(width / 2, height / 2, width / 2, 0, 2 * Math.PI); ctx.closePath(); ctx.clip()
            ctx.drawImage(src, 0, 0, width, height)
            ctx.restore()
        }
    }
    Rectangle {                       // a hover ring when the disc can be clicked (to choose a picture)
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: 2
        border.color: Theme.accent
        visible: root.interactive && mouse.containsMouse
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.interactive
        hoverEnabled: root.interactive
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
