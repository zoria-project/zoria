// NoxCat.qml — NOX's mascot (PRESETS D40): a black cat with a white belly, pixel art in the logo's colours
// (revish-assets nox-cat, assets/nox/cat-*.png), drawn at a whole multiple of its 32 pixels so it stays crisp. It rests and
// blinks now and then; while NOX works its tail swishes along the floor; when something waits for a click (an approval
// or its question) it looks down at it. With reduced motion it only rests or looks.
import QtQuick
import Quickshell
import qs.config
import qs.services

Item {
    id: root
    property int zoom: 2                                        // pixels for each of the drawing's (not "scale": Item has one)
    readonly property string mood: Nox.approvals.length > 0 || Nox.asks.length > 0 ? "glance" : Nox.busy ? "work" : "idle"
    property bool blinking: false
    property bool swished: false
    readonly property bool moving: !Config.reducedMotion && visible
    readonly property string frame: mood === "glance" ? "glance"
        : mood === "work" ? (swished && moving ? "work" : "idle")
        : blinking && moving ? "blink" : "idle"

    implicitWidth: 32 * zoom
    implicitHeight: 32 * zoom

    Image {
        anchors.centerIn: parent
        width: 32 * root.zoom
        height: 32 * root.zoom
        source: Quickshell.shellPath("assets/nox/cat-" + root.frame + ".png")
        smooth: false
        mipmap: false
    }

    Timer {                                                     // the tail, while it works
        running: root.mood === "work" && root.moving
        interval: 420
        repeat: true
        onTriggered: root.swished = !root.swished
        onRunningChanged: if (!running) root.swished = false
    }
    Timer {                                                     // a blink every few seconds, never on the beat
        running: root.mood === "idle" && root.moving
        interval: 3200
        repeat: true
        onTriggered: { interval = 2600 + Math.floor(Math.random() * 2400); root.blinking = true; unblink.restart() }
    }
    Timer { id: unblink; interval: 150; onTriggered: root.blinking = false }
}
