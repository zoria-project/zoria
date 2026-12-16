// Layer-shell surfaces have no application toplevel. Hide the surface, not the PTY,
// when the user visits another workspace.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    required property int modelData
    readonly property var entry: WorkspaceTerms.entries[modelData]
    readonly property bool passive: !!entry?.passive
    readonly property bool clearBackground: !!entry?.transparent
    screen: Quickshell.screens.find(s => s.name === entry?.output) || Quickshell.screens[0]
    visible: !!entry && KWin.current === entry.ws
    color: "transparent"
    exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "revish-desktop-terminal"
    WlrLayershell.keyboardFocus: passive ? WlrKeyboardFocus.None : WlrKeyboardFocus.OnDemand
    Region { id: emptyInput }
    mask: passive ? emptyInput : null
    anchors { top: true; left: true }
    readonly property int topGap: 12 + (Config.barPosition === "top" ? Config.barHeight + Config.barInset : 0)
    readonly property int bottomGap: 12 + (Config.barPosition === "bottom" ? Config.barHeight + Config.barInset : 0)
        + (Config.dockStyle !== "none" && Config.dockVisibility === "always" ? Config.dockIconSize + 36 : 0)
    readonly property int sw: screen?.width ?? 1280
    readonly property int sh: screen?.height ?? 720
    readonly property var tile: entry ? WorkspaceTerms.tile(WorkspaceTerms.layouts[entry.ws], modelData,
        { x: 0, y: topGap - 12, w: sw, h: sh - topGap - bottomGap + 24 }) : null
    implicitWidth: tile ? Math.max(1, tile.w) : Math.max(1, Math.min(sw - 24, entry?.w ?? 650))
    implicitHeight: tile ? Math.max(1, tile.h) : Math.max(1, Math.min(sh - topGap - bottomGap, entry?.h ?? 380))
    margins {
        left: root.tile ? root.tile.x : Math.max(12, Math.min(root.entry?.x ?? 12, root.sw - root.implicitWidth - 12))
        top: root.tile ? root.tile.y : Math.max(root.topGap, Math.min(root.entry?.y ?? root.topGap, root.sh - root.implicitHeight - root.bottomGap))
    }
    Loader {
        id: loader
        anchors.fill: parent
        focus: !root.passive
        active: !!root.entry
        source: "WorkspacePty.qml"
    }
    Binding {
        target: loader.item
        property: "clearBackground"
        value: root.clearBackground
        when: !!loader.item
    }

    // Keep the grab on this surface. On Wayland global window positions can
    // be fictitious, so account for layer margins as the surface moves.
    MouseArea {
        id: grip
        anchors.fill: parent
        enabled: !root.passive
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        hoverEnabled: true
        property int edges: 0
        property var origin
        function hit(x, y) {
            return (x < 7 ? Qt.LeftEdge : x >= width - 7 ? Qt.RightEdge : 0)
                 | (y < 7 ? Qt.TopEdge : y >= height - 7 ? Qt.BottomEdge : 0)
        }
        readonly property int hoverEdges: pressed ? edges : hit(mouseX, mouseY)
        cursorShape: {
            const e = hoverEdges
            if ((e & (Qt.LeftEdge | Qt.RightEdge)) && (e & (Qt.TopEdge | Qt.BottomEdge)))
                return e === (Qt.LeftEdge | Qt.TopEdge) || e === (Qt.RightEdge | Qt.BottomEdge)
                    ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
            if (e) return e & (Qt.LeftEdge | Qt.RightEdge) ? Qt.SizeHorCursor : Qt.SizeVerCursor
            return pressed ? Qt.ClosedHandCursor : Qt.IBeamCursor
        }
        onPressed: mouse => {
            const mods = Qt.ControlModifier | Qt.ShiftModifier
            const modified = (mouse.modifiers & mods) === mods
            if (mouse.button === Qt.RightButton && !modified) {
                WorkspaceTerms.paneMenu(root.modelData, root.margins.left + mouse.x,
                    root.margins.top + mouse.y, root.screen, root.tile)
                return
            }
            edges = modified ? (mouse.button === Qt.RightButton ? Qt.BottomEdge | Qt.RightEdge : 0)
                             : hit(mouse.x, mouse.y)
            if ((root.tile && !edges) || (!modified && (!edges || mouse.button !== Qt.LeftButton))) {
                mouse.accepted = false
                return
            }
            origin = { x: root.margins.left, y: root.margins.top, w: width, h: height,
                       tile: root.tile, px: mouse.x, py: mouse.y }
        }
        onPositionChanged: mouse => {
            if (!pressed || !origin) return
            const dx = Math.round(mouse.x - origin.px + root.margins.left - origin.x)
            const dy = Math.round(mouse.y - origin.py + root.margins.top - origin.y)
            root.adjust(origin, edges, dx, dy)
        }
        onReleased: origin = null
        onCanceled: origin = null
    }
    function adjust(o, edges, dx, dy) {
        if (o.tile) {
            if (edges & Qt.LeftEdge) WorkspaceTerms.resize(entry.ws, o.tile.left, dx)
            if (edges & Qt.RightEdge) WorkspaceTerms.resize(entry.ws, o.tile.right, dx)
            if (edges & Qt.TopEdge) WorkspaceTerms.resize(entry.ws, o.tile.top, dy)
            if (edges & Qt.BottomEdge) WorkspaceTerms.resize(entry.ws, o.tile.bottom, dy)
            return
        }
        const right = sw - 12, bottom = sh - bottomGap
        const clamp = (v, lo, hi) => Math.max(lo, Math.min(v, hi))
        if (!edges) {
            WorkspaceTerms.update(modelData, { x: clamp(o.x + dx, 12, right - o.w),
                                               y: clamp(o.y + dy, topGap, bottom - o.h) })
            return
        }
        const l = edges & Qt.LeftEdge ? clamp(o.x + dx, 12, o.x + o.w - 160) : o.x
        const t = edges & Qt.TopEdge ? clamp(o.y + dy, topGap, o.y + o.h - 90) : o.y
        const r = edges & Qt.RightEdge ? clamp(o.x + o.w + dx, o.x + 160, right) : o.x + o.w
        const b = edges & Qt.BottomEdge ? clamp(o.y + o.h + dy, o.y + 90, bottom) : o.y + o.h
        WorkspaceTerms.update(modelData, { x: l, y: t, w: r - l, h: b - t })
    }
    Connections {
        target: loader.item
        function onEndedChanged() {
            if (loader.item?.ended) Qt.callLater(() => WorkspaceTerms.close(root.modelData))
        }
    }
    Txt {
        visible: loader.status === Loader.Error
        anchors.centerIn: parent
        text: "Desktop Terminal needs QMLTermWidget (Qt 6)"
        color: Theme.fg
    }
}
