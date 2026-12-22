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
    property string source: Avatar.source
    property real cropX: 0
    property real cropY: 0
    property real cropSide: 0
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
            textFormat: Text.PlainText
            text: Avatar.initial
            color: Theme.accent
            font.family: Theme.fontDisplay
            font.pixelSize: Math.round(root.size * 0.45)
            font.weight: Font.DemiBold
        }
    }
    Canvas {
        id: face
        // Match physical pixels, including fractional output scaling.
        readonly property int pixels: Math.max(1, Math.round(Math.min(root.width,root.height) * Screen.devicePixelRatio))
        width: pixels
        height: pixels
        anchors.centerIn: parent
        anchors.alignWhenCentered: false
        scale: Math.min(root.width,root.height) / pixels
        onPixelsChanged: requestPaint()
        property string src: root.source
        readonly property rect crop: Qt.rect(root.cropX, root.cropY, root.cropSide, root.cropSide)
        onCropChanged: requestPaint()
        smooth: true
        antialiasing: true
        property string loaded: ""
        property bool ready: false
        readonly property bool squared: root.square
        onSquaredChanged: requestPaint()
        // a picture another disc has already loaded sends no imageLoaded here (the session screen and the glass start
        // menu kept showing the initial while CONTROL showed the picture, 2026-12-19), so ask at once as well
        function take() {
            loadImage(src)
            if (isImageLoaded(src)) { ready = !isImageError(src); requestPaint() }
        }
        onSrcChanged: {
            ready = false
            if (loaded !== "") unloadImage(loaded)
            loaded = src
            if (src !== "") take()
            requestPaint()
        }
        Component.onCompleted: if (src !== "") { loaded = src; take() }
        onImageLoaded: { ready = src !== "" && isImageLoaded(src) && !isImageError(src); requestPaint() }
        onPaint: {
            const ctx = getContext("2d")
            ctx.imageSmoothingEnabled = true
            ctx.clearRect(0, 0, width, height)
            if (!ready) return
            ctx.save()
            if (!root.square) { ctx.beginPath(); ctx.arc(width / 2, height / 2, width / 2, 0, 2 * Math.PI); ctx.closePath(); ctx.clip() }
            const image = crop.width > 0 ? null : ctx.createImageData(src)
            const side = image ? Math.min(image.width, image.height) : crop.width
            const x = image ? (image.width-side)/2 : crop.x
            const y = image ? (image.height-side)/2 : crop.y
            // Canvas uses a single texture sample when shrinking a large photo.
            // Average a grid of subpixel offsets within the selected square.
            if (side > 0) {
                const n = Math.min(5, Math.ceil(side / width))
                const step = side / (n*width)
                const span = side - (n-1)*step
                for (let j=0; j<n; ++j) {
                    for (let i=0; i<n; ++i) {
                        ctx.globalAlpha = 1 / (j*n + i + 1)
                        ctx.drawImage(src, x+i*step, y+j*step, span, span, 0, 0, width, height)
                    }
                }
            }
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
