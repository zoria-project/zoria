// SettingSlider.qml — a number setting: a slider to drag or click, and the exact value to type in.
// With the slider focused the arrow keys step, Page Up/Down take tenths, Home/End the ends, and the wheel steps;
// without focus the wheel scrolls the page, so scrolling past a slider never changes it.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.components

RowLayout {
    id: root
    property real value: 0
    property real from: 0
    property real to: 1
    property real stepSize: 1
    property bool decimal: false
    property string accessibleLabel: ""
    property string unit: ""
    property bool percent: false               // a 0..1 fraction shown and typed as 0..100 %
    signal moved(real value)
    spacing: 8

    readonly property real frac: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0
    function snap(v) {
        const s = stepSize > 0 ? stepSize : 1
        const n = Math.max(from, Math.min(to, Math.round((v - from) / s) * s + from))
        return decimal || percent || s < 1 ? Number(n.toFixed(4)) : Math.round(n)     // a fraction is never rounded to 0 or 1
    }
    function show(v) {
        if (percent) return String(Number((Number(v) * 100).toFixed(1)))
        return decimal ? Number(v).toFixed(3).replace(/0+$/, "").replace(/\.$/, "") : String(Math.round(Number(v)))
    }
    function step(n) { const v = snap(value + n); if (v !== value) moved(v) }

    Item {
        id: track
        Layout.preferredWidth: 168
        implicitHeight: 24
        activeFocusOnTab: true
        Accessible.role: Accessible.Slider
        Accessible.name: (root.accessibleLabel ? root.accessibleLabel + ", " : "") + root.show(root.value) + (root.percent ? " %" : root.unit ? " " + root.unit : "")
        Accessible.onIncreaseAction: root.step(root.stepSize)
        Accessible.onDecreaseAction: root.step(-root.stepSize)
        Keys.onPressed: ev => {
            const tenth = Math.max(root.stepSize, (root.to - root.from) / 10)
            if (ev.key === Qt.Key_Left || ev.key === Qt.Key_Down) root.step(-root.stepSize)
            else if (ev.key === Qt.Key_Right || ev.key === Qt.Key_Up) root.step(root.stepSize)
            else if (ev.key === Qt.Key_PageDown) root.step(-tenth)
            else if (ev.key === Qt.Key_PageUp) root.step(tenth)
            else if (ev.key === Qt.Key_Home) root.moved(root.from)
            else if (ev.key === Qt.Key_End) root.moved(root.to)
            else return
            ev.accepted = true
        }

        Rectangle {
            id: groove
            anchors.verticalCenter: parent.verticalCenter
            x: handle.width / 2
            width: parent.width - handle.width
            height: 4
            radius: Theme.radius > 0 ? 2 : 0
            color: Theme.bgRaised
            border.width: 1
            border.color: Theme.lineDim
            Rectangle {
                width: parent.width * root.frac
                height: parent.height
                radius: parent.radius
                color: root.enabled ? Theme.accent : Theme.fgFaint
            }
        }
        Rectangle {
            id: handle
            width: 14
            height: 14
            radius: Theme.radius > 0 ? width / 2 : 0
            anchors.verticalCenter: parent.verticalCenter
            x: root.frac * (parent.width - width)
            color: drag.pressed || track.activeFocus ? Theme.accent : drag.containsMouse ? Theme.fg : Theme.fgDim
            border.width: track.activeFocus ? 2 : 1
            border.color: track.activeFocus ? Theme.fg : Theme.bg
        }
        MouseArea {
            id: drag
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            function put(x) {
                const f = Math.max(0, Math.min(1, (x - handle.width / 2) / Math.max(1, width - handle.width)))
                const v = root.snap(root.from + f * (root.to - root.from))
                if (v !== root.value) root.moved(v)
            }
            onPressed: m => { track.forceActiveFocus(); put(m.x) }
            onPositionChanged: m => { if (pressed) put(m.x) }
            onWheel: w => {
                if (!track.activeFocus) { w.accepted = false; return }
                root.step((w.angleDelta.y > 0 ? 1 : -1) * root.stepSize)
            }
        }
    }

    // the exact value, with its unit inside the box like a spin box's suffix
    Rectangle {
        Layout.preferredWidth: 78
        implicitHeight: 26
        radius: Math.min(Theme.radius, 4)
        color: Theme.bg
        border.width: 1
        border.color: field.activeFocus ? Theme.accent : Theme.lineDim
        TextInput {
            id: field
            anchors.left: parent.left
            anchors.right: unitText.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.leftMargin: 6
            anchors.rightMargin: unitText.text === "" ? 7 : 4
            horizontalAlignment: TextInput.AlignRight
            verticalAlignment: TextInput.AlignVCenter
            color: Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            selectByMouse: true
            selectionColor: Theme.accent
            selectedTextColor: Theme.onAccent
            clip: true
            text: root.show(root.value)
            onActiveFocusChanged: if (activeFocus) selectAll()
            onEditingFinished: {
                const n = Number(text.replace(",", ".")) / (root.percent ? 100 : 1)
                if (text.trim() !== "" && isFinite(n) && root.snap(n) !== root.value) root.moved(root.snap(n))
                text = Qt.binding(() => root.show(root.value))
            }
        }
        Txt {
            id: unitText
            anchors.right: parent.right
            anchors.rightMargin: text === "" ? 0 : 7
            anchors.verticalCenter: parent.verticalCenter
            text: root.percent ? "%" : root.unit === "minutes" ? "min" : root.unit === "seconds" ? "s" : root.unit
            color: Theme.fgDim
            font.pixelSize: Theme.fontSmall
        }
    }
}
