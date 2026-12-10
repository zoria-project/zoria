// AvatarDisc.qml — your picture cut to a disc, or your initial on the accent's container when there is none
// (services/Avatar.qml). Drawn on a canvas: no shader, so it shows on every renderer.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    property int size: 44
    property bool interactive: false
    property bool square: false            // the picture as a square (a framed portrait), not cut to a disc
    signal clicked()
    implicitWidth: size
    implicitHeight: size

    Rectangle {
        anchors.fill: parent
        radius: root.square ? 2 : width / 2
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
        // Drawn at six times its size and shown scaled down: a canvas has one pixel a unit, whatever the screen's
        // scale, and a 512 px picture put straight into 44 of them came out coarse (the user, 2026-12-10).
        readonly property int over: 6
        width: root.size * over
        height: root.size * over
        scale: 1 / over
        transformOrigin: Item.TopLeft
        smooth: true
        antialiasing: true
        property string src: Avatar.source
        property string loaded: ""
        property bool ready: false
        readonly property bool squared: root.square
        onSquaredChanged: requestPaint()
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
            ctx.imageSmoothingEnabled = true
            ctx.clearRect(0, 0, width, height)
            if (!ready) return
            ctx.save()
            if (!root.square) { ctx.beginPath(); ctx.arc(width / 2, height / 2, width / 2, 0, 2 * Math.PI); ctx.closePath(); ctx.clip() }
            // a picture that is not square shows its middle square, never squeezed (one framed in the crop is square already)
            const probe = ctx.createImageData(src)
            const iw = probe ? probe.width : 0, ih = probe ? probe.height : 0
            if (iw > 0 && ih > 0 && iw !== ih) {
                const side = Math.min(iw, ih)
                ctx.drawImage(src, (iw - side) / 2, (ih - side) / 2, side, side, 0, 0, width, height)
            } else ctx.drawImage(src, 0, 0, width, height)
            ctx.restore()
        }
    }
    Rectangle {                       // a hover ring when the disc can be clicked (to choose a picture)
        anchors.fill: parent
        radius: root.square ? 2 : width / 2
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
