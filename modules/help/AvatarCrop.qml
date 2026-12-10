// AvatarCrop.qml — framing your picture (ROADMAP 44; services/Avatar.qml). The picture you chose lies under a square
// window with the disc drawn on it: drag it, turn the wheel or use the slider until the disc holds what you want, see
// the result small beside it, then USE THIS or CANCEL. Arrows move, + and - zoom, Enter takes it, Esc leaves everything
// as it was. The original file is never changed: the framed square becomes the shell's own copy.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Avatar.cropping
    WlrLayershell.namespace: "revish-avatar"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: Avatar.cropping ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    readonly property int view: Math.min(Theme.px(340), Math.round(height * 0.5))        // the square window's side
    readonly property real fit: Avatar.candidateW > 0 && Avatar.candidateH > 0 && view > 0 ? view / Math.min(Avatar.candidateW, Avatar.candidateH) : 1   // the picture's short side fills it
    property real zoom: 1                         // 1 = the short side fills the window; up to 6
    property real offX: 0                         // where the picture's corner is, in the window's pixels (never positive)
    property real offY: 0
    readonly property real scaleNow: fit * zoom
    function clamp() {
        offX = Math.min(0, Math.max(view - Avatar.candidateW * scaleNow, offX))
        offY = Math.min(0, Math.max(view - Avatar.candidateH * scaleNow, offY))
    }
    function centre() {
        touched = false
        zoom = 1
        offX = (view - Avatar.candidateW * fit) / 2
        offY = (view - Avatar.candidateH * fit) / 2
    }
    function setZoom(z) {                         // about the middle of the window
        const old = scaleNow, cx = (view / 2 - offX) / old, cy = (view / 2 - offY) / old
        touched = true
        zoom = Math.max(1, Math.min(6, z))
        offX = view / 2 - cx * scaleNow
        offY = view / 2 - cy * scaleNow
        clamp()
    }
    function nudge(dx, dy) { touched = true; offX += dx; offY += dy; clamp() }
    // until you move or size it, the picture stays in the middle whatever changes under it (the window's size arriving,
    // a new picture)
    property bool touched: false
    onFitChanged: if (!touched) centre()
    // the square framed, in the picture's own pixels
    readonly property real cropX: -offX / scaleNow
    readonly property real cropY: -offY / scaleNow
    readonly property real cropSide: view / scaleNow
    function take() { Avatar.frame(cropX, cropY, cropSide) }
    Connections { target: Avatar; function onCroppingChanged() { if (Avatar.cropping) { root.centre(); keys.forceActiveFocus() } } }
    Component.onCompleted: if (Avatar.cropping) { centre(); keys.forceActiveFocus() }

    Rectangle { anchors.fill: parent; color: Theme.scrim.a > 0 ? Theme.scrim : "#99000000"; MouseArea { anchors.fill: parent } }

    Box {
        anchors.centerIn: parent
        width: col.implicitWidth + 2 * (Theme.pad + 8)
        height: col.implicitHeight + 2 * (Theme.pad + 8)

        FocusScope {
            id: keys
            anchors.fill: parent
            focus: true
            Keys.onPressed: ev => {
                const step = ev.modifiers & Qt.ShiftModifier ? 40 : 10
                if (ev.key === Qt.Key_Escape) Avatar.cancelCrop()
                else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) root.take()
                else if (ev.key === Qt.Key_Left) root.nudge(step, 0)
                else if (ev.key === Qt.Key_Right) root.nudge(-step, 0)
                else if (ev.key === Qt.Key_Up) root.nudge(0, step)
                else if (ev.key === Qt.Key_Down) root.nudge(0, -step)
                else if (ev.key === Qt.Key_Plus || ev.key === Qt.Key_Equal) root.setZoom(root.zoom * 1.15)
                else if (ev.key === Qt.Key_Minus) root.setZoom(root.zoom / 1.15)
                else if (ev.key === Qt.Key_0) root.centre()
                else return
                ev.accepted = true
            }

            ColumnLayout {
                id: col
                anchors.centerIn: parent
                spacing: Theme.pad

                Txt { text: Theme.say("YOUR PICTURE"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }

                RowLayout {
                    spacing: Theme.pad + 6

                    // the window onto the picture
                    Rectangle {
                        id: frame
                        Layout.preferredWidth: root.view
                        Layout.preferredHeight: root.view
                        color: "#000000"
                        clip: true
                        Image {
                            id: picture
                            x: root.offX
                            y: root.offY
                            width: Avatar.candidateW * root.scaleNow
                            height: Avatar.candidateH * root.scaleNow
                            source: Avatar.candidate !== "" ? "file://" + Avatar.candidate : ""
                            autoTransform: true
                            asynchronous: true
                            cache: false
                            smooth: true
                        }
                        Canvas {                  // everything outside the disc dimmed, the disc's edge drawn
                            id: veil
                            anchors.fill: parent
                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.fillStyle = "rgba(0, 0, 0, 0.55)"
                                ctx.beginPath()
                                ctx.rect(0, 0, width, height)
                                ctx.arc(width / 2, height / 2, width / 2 - 1, 0, 2 * Math.PI, true)
                                ctx.fill("evenodd")
                                ctx.strokeStyle = String(Theme.accent)
                                ctx.lineWidth = 2
                                ctx.beginPath()
                                ctx.arc(width / 2, height / 2, width / 2 - 1, 0, 2 * Math.PI)
                                ctx.stroke()
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                            property real lastX: 0
                            property real lastY: 0
                            onPressed: ev => { lastX = ev.x; lastY = ev.y; keys.forceActiveFocus() }
                            onPositionChanged: ev => { if (pressed) { root.nudge(ev.x - lastX, ev.y - lastY); lastX = ev.x; lastY = ev.y } }
                            onWheel: ev => root.setZoom(root.zoom * (ev.angleDelta.y > 0 ? 1.1 : 1 / 1.1))
                        }
                    }

                    // what it will look like, and the controls
                    ColumnLayout {
                        spacing: Theme.pad
                        Layout.alignment: Qt.AlignTop
                        Txt { text: "As it will show"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                        Row {
                            spacing: 12
                            Repeater {
                                model: [96, 44, 28]
                                Canvas {               // the same framing, small and round, as the disc will show it
                                    id: small
                                    required property int modelData
                                    width: modelData; height: modelData
                                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                                    readonly property string src: picture.source
                                    readonly property real fx: root.cropX
                                    readonly property real fy: root.cropY
                                    readonly property real fs: root.cropSide
                                    onSrcChanged: { if (src !== "") loadImage(src); requestPaint() }
                                    onFxChanged: requestPaint()
                                    onFyChanged: requestPaint()
                                    onFsChanged: requestPaint()
                                    onImageLoaded: requestPaint()
                                    Component.onCompleted: if (src !== "") loadImage(src)
                                    onPaint: {
                                        const ctx = getContext("2d")
                                        ctx.clearRect(0, 0, width, height)
                                        if (src === "" || !isImageLoaded(src) || !(fs > 0)) return
                                        ctx.save()
                                        ctx.beginPath(); ctx.arc(width / 2, height / 2, width / 2, 0, 2 * Math.PI); ctx.closePath(); ctx.clip()
                                        ctx.drawImage(src, fx, fy, fs, fs, 0, 0, width, height)
                                        ctx.restore()
                                    }
                                }
                            }
                        }
                        Txt { text: "Size"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                        RowLayout {
                            spacing: 6
                            Btn { label: "−"; onClicked: root.setZoom(root.zoom / 1.15) }
                            Item {
                                Layout.preferredWidth: 150
                                Layout.preferredHeight: 22
                                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 4; color: Theme.lineDim }
                                Rectangle {
                                    x: (parent.width - width) * (root.zoom - 1) / 5
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 12; height: 18
                                    color: Theme.accent
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onPressed: ev => root.setZoom(1 + 5 * Math.max(0, Math.min(1, ev.x / width)))
                                    onPositionChanged: ev => { if (pressed) root.setZoom(1 + 5 * Math.max(0, Math.min(1, ev.x / width))) }
                                }
                            }
                            Btn { label: "+"; onClicked: root.setZoom(root.zoom * 1.15) }
                        }
                        Txt {
                            Layout.preferredWidth: 220
                            wrapMode: Text.Wrap
                            color: Avatar.status !== "" ? Theme.critical : Theme.fgFaint
                            font.pixelSize: Theme.fontSmall
                            text: Avatar.status !== "" ? Avatar.status : "Drag the picture. The wheel, + and − change its size; 0 puts it back. The file itself is not changed."
                        }
                        Item { Layout.fillHeight: true }
                        RowLayout {
                            spacing: 8
                            Btn { label: "USE THIS"; active: true; onClicked: root.take() }
                            Btn { label: "CANCEL"; onClicked: Avatar.cancelCrop() }
                        }
                    }
                }
            }
        }
    }
}
