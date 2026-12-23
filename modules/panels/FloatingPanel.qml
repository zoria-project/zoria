// FloatingPanel.qml — base of the standalone panels. A real (xdg) window: KWin moves and
// resizes it exactly like any other window, so it gets native snapping, effects and
// Alt+drag. The KWin script (kwin/zoria-shortcuts) removes the title bar.
// Drag the header to move (double-click: maximize), drag edges/corners to resize.
// Esc or Alt+F4 closes. Size and open state are remembered (services/Panels.qml).
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

FloatingWindow {
    id: root

    required property string key
    property string panelTitle: Panels.label(key)
    property string subtitle: ""
    property int defaultWidth: 520
    property int defaultHeight: 420
    property int minWidth: 320
    property int minHeight: 200
    property bool modern: false
    property bool solid: false               // a ground nothing shows through (STRATA: its rows are read, not glanced at)
    property bool headerToolsVisible: true
    readonly property bool aero: Theme.aeroBar
    // the panels' text and surface colours (one place, so a panel never mixes theme roles)
    readonly property color ink: Theme.fg
    readonly property color inkDim: Theme.fgDim
    readonly property color inkFaint: Theme.fgFaint
    readonly property color rule: Theme.line
    readonly property color ruleDim: Theme.lineDim
    readonly property color paper: Theme.bg
    readonly property color paperAlt: Theme.bgAlt
    default property alias content: body.data
    property alias headerExtra: extra.data     // buttons next to the close button

    // the window title is just the panel's name; the trailing zero-width space is the
    // invisible marker the KWin script (tamePanel) recognizes these windows by
    title: panelTitle + "\u200b"
    screen: Ui.targetScreen || Quickshell.screens[0]
    color: "transparent"
    minimumSize: Qt.size(Math.min(safeWidth, Theme.px(minWidth)), Math.min(safeHeight, Theme.px(minHeight)))
    readonly property bool normalWindow: !maximized && !fullscreen
    readonly property int barReserve: Config.barHeight + Theme.shadow + Config.barMargin * 2
    readonly property int safeWidth: screen ? screen.width : Theme.px(defaultWidth)
    readonly property int safeHeight: screen ? Math.max(Theme.px(minHeight), screen.height - barReserve) : Theme.px(defaultHeight)
    implicitWidth: Math.min(safeWidth, Panels.geom[key] ? Panels.geom[key].w : Theme.px(defaultWidth))
    implicitHeight: Math.min(safeHeight, Panels.geom[key] ? Panels.geom[key].h : Theme.px(defaultHeight))
    onMaximizedChanged: { saveTimer.stop(); restoreTimer.stop(); moveCapture.stop() }
    onFullscreenChanged: { saveTimer.stop(); restoreTimer.stop(); moveCapture.stop() }
    visible: Panels.loaded && Panels.isOpen(key) && !Ui.authPending && !Debug.off("panels")
    onVisibleChanged: if (visible) { restoreTimer.restart(); enter.restart() }
    // the panel settles in as it opens: a slight growth and a fade (a window's frame is the compositor's; this is its content)
    property real enterProgress: 1
    NumberAnimation {
        id: enter
        target: root; property: "enterProgress"
        from: Config.motionStyle === "none" || Config.motionDuration <= 0 ? 1 : 0; to: 1
        duration: Config.motionStyle === "none" ? 0 : Config.reducedMotion ? 90 : Math.max(160, Config.motionDuration)
        easing.type: Config.motionStyle === "mechanical" ? Easing.Linear : Easing.OutCubic
    }

    function closePanel() { Panels.setOpen(key, false) }
    function minimizePanel() {
        Panels.setMinimized(key, true)
        minimized = true
    }
    function restorePanel() {
        minimized = false
        // xdg-shell does not report a minimized state back to Qt. Use the
        // compositor's toplevel handle to restore a mapped Wayland window.
        const window = ToplevelManager.toplevels.values.find(w => w.title === root.title)
        if (window) { window.minimized = false; window.activate() }
        Panels.setMinimized(key, false)
    }
    Connections {
        target: ToplevelManager
        function onActiveToplevelChanged() {
            const window = ToplevelManager.activeToplevel
            if (window && window.title === root.title) Panels.setMinimized(root.key, false)
        }
    }
    Connections {
        target: Panels
        function onActivated(key) { if (key === root.key) root.restorePanel() }
        function onMinimizeRequested(key) { if (key === root.key) root.minimizePanel() }
    }
    // closed by KWin (Alt+F4, window menu): keep the remembered state in sync
    onClosed: if (!Ui.authPending && !Debug.off("panels")) closePanel()

    // Remember the size after a resize settles. Position is queried from KWin below,
    // because an xdg-toplevel cannot reliably position itself on Wayland.
    onWidthChanged: if (visible && normalWindow) saveTimer.restart()
    onHeightChanged: if (visible && normalWindow) saveTimer.restart()
    Timer {
        id: saveTimer
        interval: 500
        onTriggered: if (root.visible && root.normalWindow && root.width > 0 && root.height > 0) {
            const old = Panels.geom[root.key] || ({ x: 0, y: 0 })
            Panels.setGeometry(root.key, { x: old.x || 0, y: old.y || 0, w: root.width, h: root.height,
                positioned: old.positioned === true })
            root.capturePosition()
        }
    }
    readonly property string windowTool: Quickshell.shellPath("scripts/windows.sh")
    function capturePosition() {
        if (Compositor.nativeSession || !visible || !normalWindow || geomProc.running) return
        geomProc.command = ["sh", windowTool, "title-geom", title]
        geomProc.running = true
    }
    Process {
        id: geomProc
        stdout: StdioCollector {
            onStreamFinished: {
                const pos = text.match(/Position:\s*(-?\d+)\s*,\s*(-?\d+)/)
                const size = text.match(/Geometry:\s*(\d+)\s*x\s*(\d+)/)
                if (root.visible && root.normalWindow && pos && size) Panels.setGeometry(root.key, {
                    x: Number(pos[1]), y: Number(pos[2]), w: Number(size[1]), h: Number(size[2]), positioned: true
                })
            }
        }
    }
    Timer {
        id: moveCapture
        property int left: 0
        interval: 300
        repeat: true
        onTriggered: {
            root.capturePosition()
            if (--left <= 0) stop()
        }
    }
    Timer {
        id: restoreTimer
        interval: 450
        onTriggered: {
            const g = Panels.geom[root.key]
            if (Compositor.nativeSession || !root.visible || !root.normalWindow || !g || g.positioned !== true || !root.screen) return
            const left = root.screen.x
            const top = root.screen.y + (Config.barPosition === "top" ? root.barReserve : 0)
            const x = Math.max(left, Math.min(g.x, left + root.safeWidth - root.width))
            const y = Math.max(top, Math.min(g.y, top + root.safeHeight - root.height))
            Quickshell.execDetached(["sh", root.windowTool, "title-move", root.title, String(x), String(y)])
        }
    }

    Box {
        opacity: root.enterProgress
        scale: Config.reducedMotion ? 1 : 0.97 + 0.03 * root.enterProgress
        id: frame
        anchors.fill: parent
        anchors.rightMargin: root.normalWindow ? Theme.shadow : 0
        anchors.bottomMargin: root.normalWindow ? Theme.shadow : 0
        brackets: !root.modern
        radius: Theme.radius
        border.width: Theme.border
        border.color: root.modern ? Theme.lineDim : Theme.line
        color: root.aero ? Theme.aeroFrame : root.solid ? Theme.alpha(Theme.surface, 1) : Theme.glassPanel
        glassChrome: root.aero

        FocusScope {
            id: scope
            anchors.fill: parent
            focus: true
            Keys.onEscapePressed: root.closePanel()

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: root.aero ? 7 : Theme.pad
                spacing: root.aero ? 3 : Theme.gap

                AeroTitleBar {
                    visible: root.aero
                    Layout.fillWidth: true
                    title: root.panelTitle
                    maximized: root.maximized
                    onMoveRequested: root.startSystemMove()
                    onMinimizeRequested: root.minimizePanel()
                    onMaximizeRequested: root.maximized = !root.maximized
                    onCloseRequested: root.closePanel()
                }

                // ---- header: drag to move
                Item {
                    visible: !root.aero || root.subtitle !== "" || (root.headerToolsVisible && extra.children.length > 0)
                    Layout.fillWidth: true
                    implicitHeight: Math.round(Theme.px(root.modern ? 38 : 32) * Config.frameScaleFactor)

                    MouseArea {
                        enabled: !root.aero
                        anchors.fill: parent
                        cursorShape: Qt.OpenHandCursor
                        onPressed: {
                            scope.forceActiveFocus()
                            moveCapture.left = 8
                            moveCapture.restart()
                            root.startSystemMove()
                        }
                        onDoubleClicked: root.maximized = !root.maximized
                    }

                    RowLayout {
                        anchors.fill: parent
                        spacing: 8
                        TypeText {
                            visible: !root.aero
                            content: (Theme.tonal ? "" : "// ") + root.panelTitle
                            font.family: root.modern ? Theme.font : Theme.fontDisplay
                            font.pixelSize: root.modern ? Theme.fontNormal : Theme.fontLarge
                            font.bold: root.modern
                        }
                        Txt {
                            Layout.fillWidth: true
                            text: root.subtitle
                            color: Theme.fgDim
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                        }
                        Row { id: extra; spacing: 4 }
                        Btn {
                            visible: !root.aero
                            label: "✕"
                            flat: true
                            danger: true
                            fontSize: Theme.fontNormal
                            labelPadding: 6
                            // Fixed size instead of relying on implicit sizing: inside this
                            // header's RowLayout, Btn's own implicitWidth (derived from its
                            // Text, whose own width is bound back to Btn's width) created a
                            // binding-loop warning on every layout pass.
                            Layout.preferredWidth: Math.round(Theme.px(32) * Config.frameScaleFactor)
                            Layout.preferredHeight: Math.round(Theme.px(28) * Config.frameScaleFactor)
                            onClicked: root.closePanel()
                        }
                    }
                }

                Item {
                    id: body
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.margins: root.aero ? 6 : 0
                    Rectangle {
                        z: -1
                        anchors.fill: parent
                        anchors.margins: -6
                        color: Theme.aeroPaper
                        border.color: Theme.aeroPaperEdge
                        visible: root.aero
                    }
                }
            }
        }

        Crt { anchors.fill: parent; z: 50; running: root.visible }

        // ---- edges and corners: native resize
        Repeater {
            model: [
                { e: "l", edges: Qt.LeftEdge }, { e: "r", edges: Qt.RightEdge },
                { e: "t", edges: Qt.TopEdge }, { e: "b", edges: Qt.BottomEdge },
                { e: "tl", edges: Qt.TopEdge | Qt.LeftEdge }, { e: "tr", edges: Qt.TopEdge | Qt.RightEdge },
                { e: "bl", edges: Qt.BottomEdge | Qt.LeftEdge }, { e: "br", edges: Qt.BottomEdge | Qt.RightEdge }
            ]
            MouseArea {
                required property var modelData
                readonly property string e: modelData.e
                readonly property bool hl: e.indexOf("l") >= 0
                readonly property bool hr: e.indexOf("r") >= 0
                readonly property bool ht: e.indexOf("t") >= 0
                readonly property bool hb: e.indexOf("b") >= 0
                readonly property bool corner: e.length === 2
                readonly property int grip: corner ? 14 : 6
                z: 60
                x: hl ? 0 : hr ? frame.width - grip : 14
                y: ht ? 0 : hb ? frame.height - grip : 14
                width: (hl || hr) ? grip : frame.width - 28
                height: (ht || hb) ? grip : frame.height - 28
                hoverEnabled: true
                cursorShape: corner ? ((e === "tl" || e === "br") ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor)
                                    : ((hl || hr) ? Qt.SizeHorCursor : Qt.SizeVerCursor)
                enabled: root.normalWindow
                onPressed: root.startSystemResize(modelData.edges)
            }
        }
    }
}
