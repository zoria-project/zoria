// HareTouch.qml — a hand on the rabbit: the pointer drawn slowly over it, with no button down, strokes it.
import QtQuick

MouseArea {
    id: touch
    signal stroked()
    property real far: 0               // px of slow going so far
    property var last: null
    hoverEnabled: true
    onExited: { far = 0; last = null }
    onPositionChanged: ev => {
        const now = Date.now(), was = last
        last = { x: ev.x, y: ev.y, at: now }
        if (pressed || !was || now - was.at > 400) { far = 0; return }
        const step = Math.hypot(ev.x - was.x, ev.y - was.y)
        far = step > 1.2 * Math.max(8, now - was.at) ? 0 : far + step       // a pointer that only passes by is no hand
        if (far > 90) { far = 0; stroked() }
    }
}
