// ROADMAP 62. One small input region on the desktop, behind normal windows.
import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Io
import "hare.js" as Pet
import qs.config
import qs.services

PanelWindow {
    id: window
    property var pet: Pet.advance(null, Date.now())
    property bool ready: false
    function care(action) {
        if (!ready) return
        const next = Pet.care(pet, Date.now(), action)
        if (next.bond > pet.bond) hare.play(action)
        pet = next
        checkpoint.setText(JSON.stringify(pet))
    }
    FileView {
        id: checkpoint
        path: Quickshell.statePath("hare.json")
        printErrors: false
        blockWrites: true
        onLoaded: {
            try {
                const saved = JSON.parse(text())
                saved.time = Date.now()
                window.pet = Pet.advance(saved, saved.time)
            }
            catch (e) { console.warn("Invalid hare save", e) }
            window.ready = true
        }
        onLoadFailed: { window.ready = true; window.care("start") }
    }
    Timer {
        interval: 60000
        running: window.ready
        repeat: true
        onTriggered: {
            const now = Date.now()
            if (now - window.pet.time > 120000) window.pet.time = now
            window.pet = Pet.advance(window.pet, now)
            if (Math.floor(now / 60000) % 10 === 0) checkpoint.setText(JSON.stringify(window.pet))
        }
    }
    readonly property bool leftSide: Config.hareSide === "left"
    readonly property int inset: 14 + (Config.desktopIconSide === Config.hareSide
        && (Config.desktopIconsOn || Config.desktopShortcuts.length || Config.desktopFiles.length) ? Config.desktopIconSize + 56 : 0)
    // Move the small layer surface itself. Keep the input mask over the
    // rabbit, and reserve enough room for the care card on either side.
    property int distance: 0
    property int direction: 1
    property int steps: 0
    property int danceStep: 0
    readonly property int limit: Math.max(0, (screen ? screen.width : 0) - implicitWidth - inset
        - 14 - (Config.desktopIconSide !== Config.hareSide ? Config.desktopIconSize + 56 : 0))
    readonly property bool music: Media.musicNow.length > 0
    readonly property bool freeToMove: ready && visible && !expanded && !hit.containsMouse && !hit.pressed
        && !Config.reducedMotion && !pet.sleeping && pet.energy >= 15 && pet.food >= 20
    function stopWalking() {
        steps = 0
        if (!hare) return
        if (hare.pose === "walk" || hare.pose === "dance") hare.rest()
    }
    onFreeToMoveChanged: if (!freeToMove) stopWalking()
    onLeftSideChanged: { stopWalking(); distance = 0; direction = 1 }
    onLimitChanged: distance = Math.min(distance, limit)
    onMusicChanged: {
        stopWalking()
        danceStep = 0
        if (music && freeToMove && hare.waiting) hare.play("dance")
    }
    Timer {
        running: window.freeToMove && hare.waiting
        interval: window.steps ? 140 : window.music ? 1250 : 2800 + Math.floor(Math.random() * 2400)
        onTriggered: {
            if (window.music && ++window.danceStep % 4 !== 0) {
                hare.play(window.danceStep % 3 === 0 ? "play" : "dance")
                return
            }
            if (!window.steps) {
                if (!window.music && Math.random() < 0.4) {
                    hare.play(Math.random() < 0.5 ? "sniff" : "blink")
                    return
                }
                window.steps = 2 + Math.floor(Math.random() * 4)
                if (Math.random() < 0.3) window.direction *= -1
            }
            if (window.distance <= 0) window.direction = 1
            else if (window.distance >= window.limit) window.direction = -1
            window.steps--
            hare.play(window.limit > 0 ? "walk" : "hop")
        }
    }
    anchors { bottom: true; left: window.leftSide; right: !window.leftSide }
    margins {
        left: window.inset + window.distance
        right: window.inset + window.distance
        bottom: 14 + (Config.barPosition === "bottom" ? Config.barHeight + Config.barInset : 0)
            + (Config.dockStyle !== "none" && Config.dockVisibility === "always" ? Config.dockIconSize + 44 : 0)
    }
    property bool expanded: false
    implicitWidth: card.implicitWidth
    implicitHeight: hare.implicitHeight + card.implicitHeight + 4
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    mask: Region { item: window.expanded ? window.contentItem : hit }
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "revish-desktop"
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None

    HareCare {
        id: card
        visible: window.expanded
        pet: window.pet
        onMoveRequested: {
            window.expanded = false
            Settings.setConfig("hareSide", window.leftSide ? "right" : "left")
        }
        onHideRequested: Settings.setConfig("desktopHare", false)
        onDismissed: window.expanded = false
        onCare: action => window.care(action)
    }
    HareSprite {
        id: hare
        anchors.bottom: parent.bottom
        x: window.leftSide ? 0 : parent.width - width
        pixel: Math.max(2, Math.min(6, Config.hareSize))
        facingLeft: window.leftSide ? window.direction < 0 : window.direction > 0
        onFrameChanged: {
            if (pose !== "walk" || !window.freeToMove || frame < 2 || frame > 6) return
            const stride = [1, 3, 4, 3, 1][frame - 2] * pixel
            window.distance = Math.max(0, Math.min(window.limit, window.distance + window.direction * stride))
        }
        still: Config.reducedMotion
        sleeping: window.pet.sleeping
        mood: Pet.mood(window.pet)
    }
    function toggleCard() {
        expanded = !expanded
        if (expanded && hare.waiting) hare.play("hop")
    }
    MouseArea {
        id: hit
        anchors.fill: hare
        anchors.topMargin: (hare.recline >= 4 ? 17 : 2) * hare.pixel
        anchors.leftMargin: (hare.recline >= 4 ? 2 : 7) * hare.pixel
        anchors.rightMargin: (hare.recline >= 4 ? 2 : 7) * hare.pixel
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        hoverEnabled: true
        Accessible.role: Accessible.Button
        Accessible.name: "Toggle rabbit care card"
        Accessible.onPressAction: window.toggleCard()
        onContainsMouseChanged: Ui.middleHover(hit, containsMouse, () => window.care("feed"))
        onClicked: ev => {
            if (ev.button === Qt.MiddleButton) window.care("feed")
            else window.toggleCard()
        }
    }
}
