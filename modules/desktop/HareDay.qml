// HareDay.qml — what kind of day it is, for the rabbit (ROADMAP 209): it hears what the shell already knows and says which
// thing that leaves in today's room (burrow.js, THINGS). Nothing of what was downloaded, built or written is kept or passed on.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.services

Scope {
    id: root
    signal left(string thing)
    signal noticed()
    signal gone()                      // you have been away for an hour
    signal back()                      // and are here again
    readonly property int longJob: 180 // seconds
    readonly property int hot: 80      // °C, five looks in a row
    property int warm: 0
    property bool away: false
    property real looked: Date.now()

    function job(secs) { if (secs >= longJob) left("bolt") }
    function look(now) {
        if (now - looked >= 3600000) away = true          // it slept with the lid closed: no idle hour was seen
        looked = now
        warm = SysMon.temp >= hot ? warm + 1 : 0
        if (warm === 5) left("ember")
        if (new Date(now).getHours() < 5 && !still.isIdle) left("candle")
        greet()
    }
    function greet() {
        if (!away || hour.isIdle || ShellLock.locked) return
        away = false
        back()
    }
    onAwayChanged: if (away) gone()
    Timer { interval: 60000; running: true; repeat: true; onTriggered: root.look(Date.now()) }
    IdleMonitor { id: still; timeout: 300; respectInhibitors: true }
    IdleMonitor { id: hour; timeout: 3600; respectInhibitors: true; onIsIdleChanged: if (isIdle) root.away = true; else root.greet() }
    Connections { target: ShellLock; function onLockedChanged() { root.greet() } }
    Connections { target: Downloads; function onEnded(status) { if (status === "done") root.left("scallop") } }
    Connections {
        target: Notifs
        function onArrived(n) { if (n.appName === "Screenshot") { if (Notifs.pictureOf(n) !== "") root.left("film") } else root.noticed() }
    }
    Connections {
        target: Jobs
        function onFinished(job) { root.job((job.ended - job.started) / 1000) }
        function onBuildEnded(secs) { root.job(secs) }
    }
    Component.onCompleted: Jobs.wondered = true
    Component.onDestruction: Jobs.wondered = false
}
