// GlowIcon.qml — taskbar tile: radial glow behind the icon that follows the pointer horizontally.
// The glow colour is `glow` (set it from the icon's dominant colour, or leave the default).
import QtQuick
import qs.config

Item {
    id: root
    property alias icon: slot.data
    property color glow: Config.glowFromIcon && sampler.valid ? sampler.result : Config.aeroGlowTint
    property bool running: false
    property bool focused: false
    // A host that owns the pointer (the task strip) binds these; standalone it uses its own MouseArea.
    property bool hovered: mouse.containsMouse
    property real pointerX: mouse.mouseX
    property bool passive: false
    // Icon file to sample for the dominant colour (empty = keep `glow`).
    property url sample: ""
    readonly property color dominant: sampler.result
    signal clicked()
    signal rightClicked()
    implicitWidth: 48
    implicitHeight: 40

    Rectangle {                                    // running / focused glass tile
        anchors.fill: parent; anchors.margins: 1
        radius: 3
        visible: root.running
        color: Qt.alpha("white", root.focused ? 0.28 : 0.12)
        border.width: 1
        border.color: Qt.alpha("white", root.focused ? 0.6 : 0.35)
    }
    Item {                                         // radial glow
        anchors.fill: parent; clip: true
        opacity: root.hovered ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
        Rectangle {
            width: parent.width * 1.4; height: parent.height * 1.6
            x: Math.max(-width * 0.2, Math.min(parent.width - width * 0.8, root.pointerX - width / 2))
            y: parent.height - height * 0.7
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.alpha(root.glow, 0.0) }
                GradientStop { position: 0.45; color: Qt.alpha(root.glow, 0.55) }
                GradientStop { position: 1; color: Qt.alpha(root.glow, 0.0) }
            }
        }
    }
    Rectangle {                                    // press: darken ~10 %
        anchors.fill: parent; anchors.margins: 1; radius: 3
        color: "black"; opacity: mouse.pressed && !root.passive ? 0.10 : 0
    }
    Item { id: slot; anchors.centerIn: parent; width: 32; height: 32 }
    // Dominant colour: average of the saturated, opaque pixels of a 16x16 downsample.
    Canvas {
        id: sampler
        width: 16; height: 16; visible: false
        property color result: Config.aeroGlowTint
        property bool valid: false
        renderTarget: Canvas.Image
        onImageLoaded: requestPaint()
        onPaint: {
            if (!root.sample.toString() || !isImageLoaded(root.sample)) return
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, 16, 16)
            ctx.drawImage(root.sample, 0, 0, 16, 16)
            const d = ctx.getImageData(0, 0, 16, 16).data
            let r = 0, g = 0, b = 0, w = 0
            for (let i = 0; i < d.length; i += 4) {
                const a = d[i + 3] / 255, mx = Math.max(d[i], d[i + 1], d[i + 2]), mn = Math.min(d[i], d[i + 1], d[i + 2])
                const wt = a * (mx - mn + 8)
                r += d[i] * wt; g += d[i + 1] * wt; b += d[i + 2] * wt; w += wt
            }
            if (w > 0) { result = Qt.rgba(r / w / 255, g / w / 255, b / w / 255, 1); valid = true }
        }
        Component.onCompleted: if (root.sample.toString()) loadImage(root.sample)
    }
    Connections {
        target: root
        function onSampleChanged() {
            sampler.valid = false                      // no glow of the picture before
            sampler.result = Config.aeroGlowTint
            if (!root.sample.toString()) return
            if (sampler.isImageLoaded(root.sample)) sampler.requestPaint(); else sampler.loadImage(root.sample)
        }
    }
    MouseArea {
        id: mouse; anchors.fill: parent; hoverEnabled: true; enabled: !root.passive
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: m => m.button === Qt.RightButton ? root.rightClicked() : root.clicked()
    }
}
