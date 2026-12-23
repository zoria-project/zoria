// CartViewer.qml — a video or a picture shown full screen inside CART (Cart.view), worked from the keys or the pad
// like the rest of it, so you stay on the couch screen instead of landing in another application.
//
// A video: A / Enter plays and pauses, left and right seek 10 s, up and down change the volume, LB / RB the
// previous or next video. A picture: left and right (or LB / RB) the previous or next one. B / Esc goes back to the
// tiles; Y opens the file in your own application (and leaves CART). The bar at the bottom shows the name, the time
// and the buttons, and fades after a few seconds while a video plays.
import QtQuick
import QtMultimedia
import qs.config
import qs.services

Rectangle {
    id: root
    property real u: 1
    readonly property var item: Cart.viewItem
    readonly property bool isVideo: !!Cart.viewing && Cart.viewing.kind === "video"
    visible: !!Cart.viewing
    color: "black"

    // the music stops while a video plays (it does not start again by itself)
    onIsVideoChanged: if (isVideo) { if (Media.otherPlaying) Media.toggle(Media.other); Cart.localPause() }

    function act(word) {
        poke()
        switch (word) {
        case "back": Cart.endView(); break
        case "accept": case "x": if (isVideo) toggle(); break
        case "left": if (isVideo) seek(-10000); else Cart.viewStep(-1); break
        case "right": if (isVideo) seek(10000); else Cart.viewStep(1); break
        case "up": if (isVideo) audio.volume = Math.min(1, audio.volume + 0.1); break
        case "down": if (isVideo) audio.volume = Math.max(0, audio.volume - 0.1); break
        case "prev": Cart.viewStep(-1); break
        case "next": Cart.viewStep(1); break
        case "y": if (item) Cart.openFile(item.path); break
        case "home": Cart.endView(); Cart.setPivot(0); break
        case "menu": case "leave": Cart.close(); break
        }
    }
    function toggle() { if (player.playbackState === MediaPlayer.PlayingState) player.pause(); else player.play() }
    function seek(ms) { if (player.seekable) player.position = Math.max(0, Math.min(player.duration, player.position + ms)) }
    function clock(ms) {
        const s = Math.max(0, Math.floor(ms / 1000)), h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, ss = s % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : String(m)) + ":" + String(ss).padStart(2, "0")
    }

    // the bar shows again on any word and fades while a video plays
    property bool chrome: true
    function poke() { chrome = true; fade.restart() }
    Timer { id: fade; interval: 3500; onTriggered: root.chrome = !(root.isVideo && player.playbackState === MediaPlayer.PlayingState) }

    MediaPlayer {
        id: player
        source: root.visible && root.isVideo && root.item ? QuickLook.urlOf(root.item.path) : ""
        videoOutput: out
        audioOutput: AudioOutput { id: audio; volume: 0.8; muted: Cart.silent }
        onSourceChanged: if (source != "") { play(); root.poke() }
        onPlaybackStateChanged: {
            Cart.viewState = playbackState === MediaPlayer.PlayingState ? "playing"
                           : playbackState === MediaPlayer.PausedState ? "paused" : (Cart.viewState === "error" ? "error" : "ended")
            root.poke()
        }
        onErrorOccurred: (error, message) => { Cart.viewState = "error"; root.chrome = true }
    }
    onVisibleChanged: if (!visible) player.stop()

    VideoOutput {
        id: out
        anchors.fill: parent
        visible: root.isVideo
        fillMode: VideoOutput.PreserveAspectFit
    }
    Image {
        id: pic
        anchors.fill: parent
        visible: !root.isVideo
        source: root.visible && !root.isVideo && root.item ? QuickLook.urlOf(root.item.path) : ""
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        autoTransform: true
        sourceSize.width: Math.round(root.width)
        sourceSize.height: Math.round(root.height)
        onStatusChanged: if (!root.isVideo && root.visible) Cart.viewState = status === Image.Ready ? "shown" : status === Image.Error ? "error" : ""
    }
    Text {
        anchors.centerIn: parent
        visible: Cart.viewState === "error"
        text: root.isVideo ? "This video cannot be played here.  Y opens it in your own player." : "This picture cannot be shown."
        color: "white"
        font.family: CartStyle.face; font.pixelSize: Math.round(26 * root.u); font.weight: Font.Light
    }

    // the bar: the name, the time, a progress line and the buttons
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 150 * root.u
        opacity: root.chrome ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.anim > 0 ? 250 : 0 } }
        gradient: Gradient {
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.85) }
        }
        Text {
            x: 80 * root.u; y: 34 * root.u
            width: parent.width - 400 * root.u
            textFormat: Text.PlainText
            text: root.item ? root.item.name : ""
            color: "white"
            elide: Text.ElideRight
            font.family: CartStyle.face; font.pixelSize: Math.round(30 * root.u); font.weight: Font.Light
        }
        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            anchors { right: parent.right; rightMargin: 80 * root.u }
            y: 42 * root.u
            textFormat: Text.PlainText
            text: root.isVideo ? root.clock(player.position) + " / " + root.clock(player.duration)
                               : (Cart.viewing ? (Cart.viewing.index + 1) + " / " + Cart.viewList.length : "")
            color: "white"; opacity: 0.8
            font.family: CartStyle.face; font.pixelSize: Math.round(18 * root.u)
        }
        Rectangle {
            visible: root.isVideo
            x: 80 * root.u; y: 84 * root.u
            width: parent.width - 160 * root.u; height: Math.max(2, 3 * root.u)
            color: Qt.rgba(1, 1, 1, 0.25)
            Rectangle {
                width: player.duration > 0 ? parent.width * player.position / player.duration : 0
                height: parent.height
                color: Theme.accent
            }
        }
        Text {
            x: 80 * root.u; y: 104 * root.u
            text: root.isVideo
                ? (Cart.pad ? "A play / pause    ◀ ▶ 10 s    ▲ ▼ volume    LB RB previous / next    Y your player    B back"
                            : "Enter play / pause    ← → 10 s    ↑ ↓ volume    Q E previous / next    Y your player    Esc back")
                : (Cart.pad ? "◀ ▶ previous / next    Y your viewer    B back" : "← → previous / next    Y your viewer    Esc back")
            color: "white"; opacity: 0.7
            font.family: CartStyle.face; font.pixelSize: Math.round(15 * root.u)
        }
    }
}
