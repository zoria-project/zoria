// GroupWindows.qml — the Program Manager's MDI workspace (PRESETS 13.8):
// classic menu bar (File / Options / Window / Help), Tile & Cascade layout modes,
// minimisable/maximisable/scrollable group windows showing all applications with crisp 32x32 pixel icons
// rendered at 44 px (or 32/56 px), keyboard navigation, right-click context menu, and bottom minimised group icons.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: root
    required property var launcher
    clip: true

    // MDI state
    property string layoutMode: "tile"          // "tile" | "cascade"
    property int baseIconSize: 44               // 32 | 44 | 56
    readonly property int iconPx: Theme.px(baseIconSize)
    readonly property int cellW: Math.max(Theme.px(92), iconPx + Theme.px(44))
    readonly property int cellH: iconPx + Theme.px(38)
    property string maximizedGroup: ""          // "" = none, else group label
    property var minimizedMap: ({})             // { LABEL: true }
    property var zOrder: []                     // labels ordered back-to-front for cascade
    property var posOverrides: ({})             // { LABEL: { x, y } } dragged positions in cascade
    property string selectedAppId: ""
    property int selectedIndex: 0
    property string openMenu: ""                // "" | "file" | "options" | "window" | "help"
    property var contextApp: null
    property real contextX: 0
    property real contextY: 0
    property string selectedMinGroup: ""

    readonly property var groups: {
        const out = [{ label: "FAVORITES", apps: launcher.pinnedApps }]
        for (const g of launcher.categoryGroups)
            out.push({ label: g.label, apps: launcher.apps.filter(e => launcher.categoryFor(e) === g.label) })
        return out.filter(g => g.apps.length > 0)
    }

    readonly property var visibleGroups: {
        if (maximizedGroup !== "")
            return groups.filter(g => g.label === maximizedGroup)
        return groups.filter(g => !minimizedMap[g.label])
    }
    readonly property var minimizedGroups: maximizedGroup !== "" ? [] : groups.filter(g => !!minimizedMap[g.label])

    function prettyGroup(label) {
        return String(label || "").split(/\s+/).map(w => w.charAt(0) + w.slice(1).toLowerCase()).join(" ")
    }

    function pinKeyFor(entry) {
        if (!entry || !entry.id) return ""
        const raw = String(entry.id), bare = raw.replace(/\.desktop$/, "")
        if (Pins.has(raw)) return raw
        if (Pins.has(bare)) return bare
        return raw
    }
    function isPinned(entry) {
        if (!entry || !entry.id) return false
        const raw = String(entry.id), bare = raw.replace(/\.desktop$/, "")
        return Pins.has(raw) || Pins.has(bare)
    }

    function activateGroup(label) {
        launcher.plasmaCategory = label
        const next = zOrder.filter(l => l !== label)
        next.push(label)
        zOrder = next
        const grp = groups.find(g => g.label === label)
        if (grp && grp.apps.length > 0) {
            const idx = grp.apps.findIndex(a => a.id === selectedAppId)
            selectedIndex = idx >= 0 ? idx : 0
            selectedAppId = grp.apps[selectedIndex].id
        }
    }

    function setMinimized(label, on) {
        const m = Object.assign({}, minimizedMap)
        if (on) {
            m[label] = true
            if (maximizedGroup === label) maximizedGroup = ""
        } else {
            delete m[label]
        }
        minimizedMap = m
        if (!on) activateGroup(label)
        else {
            const open = groups.find(g => !m[g.label])
            if (open) activateGroup(open.label)
        }
    }

    function toggleMaximize(label) {
        if (minimizedMap[label]) setMinimized(label, false)
        maximizedGroup = (maximizedGroup === label ? "" : label)
        activateGroup(label)
    }

    function restoreAll() {
        minimizedMap = ({})
        maximizedGroup = ""
        posOverrides = ({})
    }

    function minimizeAll() {
        maximizedGroup = ""
        const m = {}
        for (const g of groups) m[g.label] = true
        minimizedMap = m
    }

    function cycleIconSize() {
        baseIconSize = baseIconSize === 44 ? 56 : baseIconSize === 56 ? 32 : 44
    }

    function currentGroupObj() {
        return groups.find(g => g.label === launcher.plasmaCategory) || (visibleGroups.length > 0 ? visibleGroups[0] : null)
    }

    function selectApp(groupLabel, app, index) {
        openMenu = ""
        contextApp = null
        launcher.plasmaCategory = groupLabel
        const next = zOrder.filter(l => l !== groupLabel)
        next.push(groupLabel)
        zOrder = next
        selectedIndex = index
        selectedAppId = app ? app.id : ""
    }

    function openContext(groupLabel, app, index, item, mx, my) {
        selectApp(groupLabel, app, index)
        const pt = item.mapToItem(root, mx, my)
        contextX = Math.max(6, Math.min(root.width - Theme.px(196), pt.x))
        contextY = Math.max(Theme.px(30), Math.min(root.height - Theme.px(124), pt.y))
        contextApp = app
    }

    // Keyboard navigation delegated from Launcher.qml when Program Manager has focus
    function handle(key) {
        if (openMenu !== "" || contextApp !== null) {
            if (key === Qt.Key_Escape) { openMenu = ""; contextApp = null; return true }
        }
        const grp = currentGroupObj()
        if (!grp || grp.apps.length === 0) return false
        const cols = Math.max(1, Math.floor(((maximizedGroup !== "" ? mdiArea.width - 20 : frameW - 20)) / cellW))
        let idx = grp.apps.findIndex(a => a.id === selectedAppId)
        if (idx < 0) idx = 0
        if (key === Qt.Key_Right) {
            idx = Math.min(grp.apps.length - 1, idx + 1)
            selectApp(grp.label, grp.apps[idx], idx)
            return true
        }
        if (key === Qt.Key_Left) {
            idx = Math.max(0, idx - 1)
            selectApp(grp.label, grp.apps[idx], idx)
            return true
        }
        if (key === Qt.Key_Down) {
            idx = Math.min(grp.apps.length - 1, idx + cols)
            selectApp(grp.label, grp.apps[idx], idx)
            return true
        }
        if (key === Qt.Key_Up) {
            idx = Math.max(0, idx - cols)
            selectApp(grp.label, grp.apps[idx], idx)
            return true
        }
        if (key === Qt.Key_Return || key === Qt.Key_Enter) {
            if (minimizedMap[grp.label]) { setMinimized(grp.label, false); return true }
            const target = grp.apps[idx]
            if (target) launcher.launchApp(target)
            return true
        }
        return false
    }

    Component.onCompleted: {
        if (groups.length > 0) activateGroup(groups[0].label)
    }

    readonly property int frameW: Math.max(Theme.px(280), Math.floor((mdiArea.width - 20) / 2))
    readonly property int tileH: Math.max(Theme.px(214), Math.floor((mdiArea.height - (minimizedGroups.length > 0 ? Theme.px(74) : 12) - 16) / 2))

    // ---------------------------------------------------- Classic Program Manager Menu & Toolbar
    Rectangle {
        id: menuStrip
        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
        height: Theme.px(28)
        color: Theme.surface
        border.width: 1; border.color: "#000000"
        z: 30

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 4; anchors.rightMargin: 6
            spacing: 2

            Repeater {
                model: [
                    { key: "file", label: "<u>F</u>ile" },
                    { key: "options", label: "<u>O</u>ptions" },
                    { key: "window", label: "<u>W</u>indow" },
                    { key: "help", label: "<u>H</u>elp" }
                ]
                Rectangle {
                    id: mbItem
                    required property var modelData
                    readonly property bool active: root.openMenu === modelData.key
                    Layout.preferredWidth: mbTxt.implicitWidth + 16
                    Layout.fillHeight: true
                    Layout.topMargin: 2; Layout.bottomMargin: 2
                    color: active || mbMouse.containsMouse ? Theme.accent : "transparent"
                    Text {
                        id: mbTxt
                        anchors.centerIn: parent
                        textFormat: Text.StyledText
                        text: mbItem.modelData.label
                        color: mbItem.active || mbMouse.containsMouse ? Theme.onAccent : Theme.fg
                        font.family: Theme.font; font.pixelSize: Theme.fontNormal
                    }
                    MouseArea {
                        id: mbMouse
                        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.contextApp = null
                            root.openMenu = (root.openMenu === mbItem.modelData.key ? "" : mbItem.modelData.key)
                        }
                        onEntered: if (root.openMenu !== "") root.openMenu = mbItem.modelData.key
                    }
                }
            }

            Item { Layout.fillWidth: true }

            // Quick MDI action buttons
            Repeater {
                model: [
                    { label: "Tile", on: root.layoutMode === "tile" && root.maximizedGroup === "", run: () => { root.maximizedGroup = ""; root.layoutMode = "tile" } },
                    { label: "Cascade", on: root.layoutMode === "cascade" && root.maximizedGroup === "", run: () => { root.maximizedGroup = ""; root.layoutMode = "cascade" } },
                    { label: "Icons " + root.baseIconSize, on: false, run: () => root.cycleIconSize() },
                    { label: "Restore", on: false, run: () => root.restoreAll() }
                ]
                Rectangle {
                    id: tbBtn
                    required property var modelData
                    Layout.preferredWidth: tbLbl.implicitWidth + 14
                    Layout.preferredHeight: Theme.px(21)
                    color: modelData.on ? Theme.accent : Theme.bgRaised
                    border.width: 1; border.color: "#000000"
                    Rectangle { visible: !tbBtn.modelData.on && !tbMouse.pressed; x: 1; y: 1; width: parent.width - 2; height: 1; color: Theme.bevelLight }
                    Rectangle { visible: !tbBtn.modelData.on && !tbMouse.pressed; x: 1; y: 1; width: 1; height: parent.height - 2; color: Theme.bevelLight }
                    Text {
                        id: tbLbl
                        anchors.centerIn: parent
                        text: tbBtn.modelData.label
                        color: tbBtn.modelData.on ? Theme.onAccent : Theme.fg
                        font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: tbBtn.modelData.on
                    }
                    MouseArea {
                        id: tbMouse
                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                        onClicked: { root.openMenu = ""; root.contextApp = null; tbBtn.modelData.run() }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------- MDI Workspace Area
    Rectangle {
        id: mdiArea
        anchors.top: menuStrip.bottom
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.topMargin: 2
        color: Theme.surface
        border.width: 1; border.color: Theme.bevelDark
        clip: true

        MouseArea {
            anchors.fill: parent
            onClicked: { root.openMenu = ""; root.contextApp = null }
        }

        // ---------------- TILE or MAXIMIZED view
        Flickable {
            id: tileFlick
            visible: root.layoutMode === "tile" || root.maximizedGroup !== ""
            anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
            anchors.bottom: minTray.visible ? minTray.top : parent.bottom
            anchors.margins: 6
            clip: true
            contentWidth: width
            contentHeight: root.maximizedGroup !== "" ? height : tileFlow.implicitHeight + 8
            boundsBehavior: Flickable.StopAtBounds

            Flow {
                id: tileFlow
                width: tileFlick.width
                spacing: 8
                Repeater {
                    model: (root.layoutMode === "tile" || root.maximizedGroup !== "") ? root.visibleGroups : []
                    delegate: groupWindowComp
                }
            }
        }

        // ---------------- CASCADE view (overlapping movable MDI windows)
        Item {
            id: cascadeStage
            visible: root.layoutMode === "cascade" && root.maximizedGroup === ""
            anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
            anchors.bottom: minTray.visible ? minTray.top : parent.bottom
            clip: true

            Repeater {
                model: cascadeStage.visible ? root.visibleGroups : []
                delegate: Loader {
                    id: casLoader
                    required property var modelData
                    required property int index
                    readonly property var overridePos: root.posOverrides[modelData.label] || null
                    x: overridePos ? overridePos.x : 14 + (index % 6) * Theme.px(26)
                    y: overridePos ? overridePos.y : 10 + (index % 6) * Theme.px(26)
                    width: Math.min(cascadeStage.width - 28, Math.max(Theme.px(380), Math.round(cascadeStage.width * 0.66)))
                    height: Math.min(cascadeStage.height - 24, Math.max(Theme.px(230), Math.round(cascadeStage.height * 0.68)))
                    z: {
                        const zi = root.zOrder.indexOf(modelData.label)
                        return zi >= 0 ? zi + 1 : index + 1
                    }
                    sourceComponent: groupWindowComp
                    property bool cascaded: true
                }
            }
        }

        // ---------------- Bottom Minimised Group-Icons Row (MDI classic)
        Rectangle {
            id: minTray
            visible: root.minimizedGroups.length > 0
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            height: Theme.px(70)
            color: Qt.darker(Theme.surface, 1.06)
            border.width: 1; border.color: Theme.bevelDark

            Flickable {
                anchors.fill: parent; anchors.margins: 4
                contentWidth: minRow.implicitWidth; contentHeight: height
                clip: true
                Row {
                    id: minRow
                    height: parent.height
                    spacing: 10
                    Repeater {
                        model: root.minimizedGroups
                        Item {
                            id: minItem
                            required property var modelData
                            readonly property bool chosen: root.selectedMinGroup === modelData.label
                            width: Theme.px(88); height: parent.height
                            Image {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 2
                                width: Theme.px(36); height: Theme.px(36)
                                source: "file://" + Quickshell.shellPath("assets/pixel-icons/32/group.png")
                                smooth: false
                                fillMode: Image.PreserveAspectFit
                            }
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: Theme.px(40)
                                width: Math.min(parent.width - 2, minCap.implicitWidth + 8)
                                height: Theme.px(18)
                                color: minItem.chosen ? Theme.accent : "transparent"
                                Text {
                                    id: minCap
                                    anchors.centerIn: parent
                                    width: minItem.width - 6
                                    text: root.prettyGroup(minItem.modelData.label) + " (" + minItem.modelData.apps.length + ")"
                                    elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
                                    color: minItem.chosen ? Theme.onAccent : Theme.fg
                                    font.family: Theme.font; font.pixelSize: Theme.fontSmall
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.selectedMinGroup = minItem.modelData.label
                                onDoubleClicked: root.setMinimized(minItem.modelData.label, false)
                            }
                        }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------- Reusable MDI Group Window Component
    Component {
        id: groupWindowComp
        Rectangle {
            id: group
            // Supports direct Repeater (modelData) or Loader wrapper (parent.modelData)
            property var groupData: typeof modelData !== "undefined" ? modelData : (parent && parent.modelData ? parent.modelData : { label: "", apps: [] })
            readonly property bool inCascade: !!(parent && parent.cascaded)
            readonly property bool isMax: root.maximizedGroup === groupData.label
            readonly property bool active: root.launcher.plasmaCategory === groupData.label
            width: inCascade ? parent.width : isMax ? tileFlick.width : root.frameW
            height: inCascade ? parent.height : isMax ? tileFlick.height : root.tileH
            color: Theme.bgAlt
            border.width: 2; border.color: "#000000"

            // Outer Win 3.1 double-frame inner bevel
            Rectangle {
                x: 2; y: 2; width: parent.width - 4; height: parent.height - 4
                color: "transparent"; border.width: 1; border.color: group.active ? Theme.accent : Theme.lineDim
            }

            // Title bar
            Rectangle {
                id: bar
                x: 3; y: 3; width: parent.width - 6; height: Theme.px(24)
                color: group.active ? Theme.accent : Theme.surface

                // System menu box [-]
                Rectangle {
                    id: sysBox
                    x: 0; y: 0; width: parent.height; height: parent.height
                    color: Theme.bgRaised; border.width: 1; border.color: "#000000"
                    Rectangle { x: 1; y: 1; width: parent.width - 2; height: 1; color: Theme.bevelLight }
                    Rectangle {
                        anchors.centerIn: parent
                        width: Math.round(parent.width * 0.48); height: 3
                        color: "#ffffff"; border.width: 1; border.color: "#000000"
                    }
                    MouseArea {
                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                        onClicked: { root.activateGroup(group.groupData.label); root.setMinimized(group.groupData.label, true) }
                    }
                }

                // Title text + drag/double-click maximize
                Text {
                    anchors.left: sysBox.right; anchors.right: minBtn.left
                    anchors.top: parent.top; anchors.bottom: parent.bottom
                    anchors.margins: 4
                    verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: root.prettyGroup(group.groupData.label) + " (" + group.groupData.apps.length + ")"
                    color: group.active ? Theme.onAccent : Theme.fg
                    font.family: Theme.fontDisplay; font.pixelSize: Theme.fontNormal; font.bold: true
                }
                MouseArea {
                    anchors.left: sysBox.right; anchors.right: minBtn.left
                    anchors.top: parent.top; anchors.bottom: parent.bottom
                    property real pressX: 0
                    property real pressY: 0
                    onPressed: ev => {
                        root.openMenu = ""
                        root.contextApp = null
                        root.activateGroup(group.groupData.label)
                        pressX = ev.x; pressY = ev.y
                    }
                    onPositionChanged: ev => {
                        if (!pressed || !group.inCascade || !group.parent) return
                        const nx = Math.max(0, Math.min(cascadeStage.width - group.width, group.parent.x + ev.x - pressX))
                        const ny = Math.max(0, Math.min(cascadeStage.height - group.height, group.parent.y + ev.y - pressY))
                        const p = Object.assign({}, root.posOverrides)
                        p[group.groupData.label] = { x: nx, y: ny }
                        root.posOverrides = p
                    }
                    onDoubleClicked: root.toggleMaximize(group.groupData.label)
                }

                // Minimize button [▼]
                Rectangle {
                    id: minBtn
                    anchors.right: maxBtn.left; anchors.top: parent.top
                    width: parent.height; height: parent.height
                    color: Theme.bgRaised; border.width: 1; border.color: "#000000"
                    Rectangle { x: 1; y: 1; width: parent.width - 2; height: 1; color: Theme.bevelLight }
                    Rectangle { x: 1; y: 1; width: 1; height: parent.height - 2; color: Theme.bevelLight }
                    Text { anchors.centerIn: parent; text: "\u25BC"; color: "#000000"; font.pixelSize: Theme.px(10) }
                    MouseArea {
                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                        onClicked: root.setMinimized(group.groupData.label, true)
                    }
                }

                // Maximize / Restore button [▲ / ❐]
                Rectangle {
                    id: maxBtn
                    anchors.right: parent.right; anchors.top: parent.top
                    width: parent.height; height: parent.height
                    color: Theme.bgRaised; border.width: 1; border.color: "#000000"
                    Rectangle { x: 1; y: 1; width: parent.width - 2; height: 1; color: Theme.bevelLight }
                    Rectangle { x: 1; y: 1; width: 1; height: parent.height - 2; color: Theme.bevelLight }
                    Text { anchors.centerIn: parent; text: group.isMax ? "\u25C6" : "\u25B2"; color: "#000000"; font.pixelSize: Theme.px(10) }
                    MouseArea {
                        anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                        onClicked: root.toggleMaximize(group.groupData.label)
                    }
                }

                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#000000" }
            }

            // Scrollable icon grid showing ALL applications in the group (never truncated!)
            Flickable {
                id: appFlick
                x: 6; y: bar.y + bar.height + 4
                width: parent.width - (needScroll ? Theme.px(24) : 12)
                height: parent.height - y - 6
                clip: true
                contentWidth: width
                contentHeight: appFlow.implicitHeight + 6
                boundsBehavior: Flickable.StopAtBounds
                readonly property bool needScroll: contentHeight > height + 2

                Flow {
                    id: appFlow
                    width: appFlick.width
                    spacing: 4
                    Repeater {
                        model: group.groupData.apps
                        Item {
                            id: cell
                            required property var modelData
                            required property int index
                            readonly property bool selected: group.active && root.selectedAppId === modelData.id
                            width: root.cellW; height: root.cellH

                            AppIcon {
                                id: appIco
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: 3
                                width: root.iconPx; height: root.iconPx
                                source: root.launcher.iconPathFor(cell.modelData.icon)
                                fallbackText: cell.modelData.name
                                iconHint: cell.modelData.icon + " " + cell.modelData.id
                                ink: Theme.fg
                            }

                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: appIco.y + appIco.height + 3
                                width: Math.min(parent.width - 2, Math.max(Theme.px(44), capTxt.implicitWidth + 8))
                                height: Math.min(Theme.px(32), capTxt.implicitHeight + 4)
                                color: cell.selected ? Theme.accent : "transparent"
                                border.width: cell.selected ? 1 : 0
                                border.color: cell.selected ? Theme.onAccent : "transparent"

                                Text {
                                    id: capTxt
                                    anchors.centerIn: parent
                                    width: cell.width - 8
                                    text: cell.modelData.name
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignHCenter
                                    color: cell.selected ? Theme.onAccent : Theme.fg
                                    font.family: Theme.font; font.pixelSize: Theme.fontSmall
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: ev => {
                                    if (ev.button === Qt.RightButton)
                                        root.openContext(group.groupData.label, cell.modelData, cell.index, cell, ev.x, ev.y)
                                    else
                                        root.selectApp(group.groupData.label, cell.modelData, cell.index)
                                }
                                onDoubleClicked: ev => {
                                    if (ev.button === Qt.LeftButton)
                                        root.launcher.launchApp(cell.modelData)
                                }
                            }
                        }
                    }
                }
            }

            // Classic retro vertical scrollbar track + thumb when group overflows
            Rectangle {
                visible: appFlick.needScroll
                anchors.right: parent.right; anchors.rightMargin: 3
                y: bar.y + bar.height + 1
                width: Theme.px(14)
                height: parent.height - y - 4
                color: Theme.surface
                border.width: 1; border.color: "#000000"

                Rectangle {
                    x: 1
                    width: parent.width - 2
                    readonly property real ratio: Math.min(1, appFlick.height / Math.max(1, appFlick.contentHeight))
                    height: Math.max(Theme.px(18), Math.round((parent.height - 2) * ratio))
                    y: 1 + Math.round((parent.height - 2 - height) * (appFlick.contentY / Math.max(1, appFlick.contentHeight - appFlick.height)))
                    color: Theme.bgRaised
                    border.width: 1; border.color: "#000000"
                    Rectangle { x: 1; y: 1; width: parent.width - 2; height: 1; color: Theme.bevelLight }
                    Rectangle { x: 1; y: 1; width: 1; height: parent.height - 2; color: Theme.bevelLight }
                }
            }
        }
    }

    // ---------------------------------------------------- Classic Dropdown Menus (File / Options / Window / Help)
    Rectangle {
        id: dropMenu
        visible: root.openMenu !== ""
        z: 50
        x: root.openMenu === "options" ? Theme.px(48) : root.openMenu === "window" ? Theme.px(110) : root.openMenu === "help" ? Theme.px(174) : 4
        y: menuStrip.height
        width: Theme.px(210)
        height: dropCol.implicitHeight + 8
        color: Theme.surface
        border.width: 2; border.color: "#000000"

        readonly property var entries: {
            if (root.openMenu === "file") {
                const grp = root.currentGroupObj()
                const app = grp ? grp.apps.find(a => a.id === root.selectedAppId) : null
                return [
                    { label: app ? "Open " + app.name : "Open Selected", enabled: !!app, run: () => { if (app) root.launcher.launchApp(app) } },
                    { label: "Run Command...", enabled: true, run: () => { root.launcher.inputField.text = ">"; root.launcher.inputField.cursorPosition = 1; root.launcher.inputField.forceActiveFocus() } },
                    { sep: true },
                    { label: app && root.isPinned(app) ? "Unpin from Favorites" : "Pin to Favorites", enabled: !!app, run: () => { if (app) Pins.toggle(root.pinKeyFor(app)) } },
                    { sep: true },
                    { label: "Close Groups", enabled: true, run: () => { Ui.launcher = false } }
                ]
            }
            if (root.openMenu === "options") {
                return [
                    { label: (root.baseIconSize === 32 ? "\u2713 " : "   ") + "Compact Icons (32 px)", enabled: true, run: () => { root.baseIconSize = 32 } },
                    { label: (root.baseIconSize === 44 ? "\u2713 " : "   ") + "Standard Icons (44 px)", enabled: true, run: () => { root.baseIconSize = 44 } },
                    { label: (root.baseIconSize === 56 ? "\u2713 " : "   ") + "Large Icons (56 px)", enabled: true, run: () => { root.baseIconSize = 56 } },
                    { sep: true },
                    { label: "System Settings...", enabled: true, run: () => { Ui.launcher = false; Panels.setOpen("cfg", true) } }
                ]
            }
            if (root.openMenu === "window") {
                const base = [
                    { label: (root.layoutMode === "tile" && root.maximizedGroup === "" ? "\u2713 " : "   ") + "Tile Side-by-Side", enabled: true, run: () => { root.maximizedGroup = ""; root.layoutMode = "tile" } },
                    { label: (root.layoutMode === "cascade" && root.maximizedGroup === "" ? "\u2713 " : "   ") + "Cascade Windows", enabled: true, run: () => { root.maximizedGroup = ""; root.layoutMode = "cascade" } },
                    { label: "   Restore All Groups", enabled: true, run: () => root.restoreAll() },
                    { label: "   Minimize All Groups", enabled: true, run: () => root.minimizeAll() },
                    { sep: true }
                ]
                const gs = root.groups.slice(0, 9).map((g, idx) => ({
                    label: (root.launcher.plasmaCategory === g.label ? "\u2713 " : "   ") + (idx + 1) + " " + root.prettyGroup(g.label),
                    enabled: true,
                    run: () => { root.setMinimized(g.label, false); if (root.maximizedGroup !== "" && root.maximizedGroup !== g.label) root.maximizedGroup = g.label; root.activateGroup(g.label) }
                }))
                return base.concat(gs)
            }
            if (root.openMenu === "help") {
                return [
                    { label: "Keyboard Shortcuts...", enabled: true, run: () => { Ui.launcher = false; Ui.toggleHelp() } },
                    { label: "Task List...", enabled: true, run: () => { Ui.launcher = false; Ui.taskList = true } },
                    { label: "Welcome Guide...", enabled: true, run: () => { Ui.launcher = false; Ui.openWelcome() } }
                ]
            }
            return []
        }

        Column {
            id: dropCol
            x: 4; y: 4; width: parent.width - 8
            Repeater {
                model: dropMenu.entries
                Item {
                    id: dmRow
                    required property var modelData
                    width: dropCol.width
                    height: modelData.sep ? 7 : Theme.px(23)

                    Rectangle {
                        visible: !!dmRow.modelData.sep
                        x: 2; y: 3; width: parent.width - 4; height: 1; color: Theme.bevelDark
                    }
                    Rectangle {
                        visible: !dmRow.modelData.sep
                        anchors.fill: parent
                        color: dmMouse.containsMouse && dmRow.modelData.enabled ? Theme.accent : "transparent"
                        Text {
                            anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 6; anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            text: dmRow.modelData.label || ""
                            elide: Text.ElideRight
                            color: !dmRow.modelData.enabled ? Theme.fgFaint : dmMouse.containsMouse ? Theme.onAccent : Theme.fg
                            font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        }
                        MouseArea {
                            id: dmMouse
                            anchors.fill: parent; hoverEnabled: true
                            enabled: !dmRow.modelData.sep && !!dmRow.modelData.enabled
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                const fn = dmRow.modelData.run
                                root.openMenu = ""
                                if (fn) fn()
                            }
                        }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------- Right-Click App Context Menu
    Rectangle {
        id: ctxPopup
        visible: root.contextApp !== null
        z: 60
        x: root.contextX; y: root.contextY
        width: Theme.px(190)
        height: ctxCol.implicitHeight + 8
        color: Theme.surface
        border.width: 2; border.color: "#000000"

        Column {
            id: ctxCol
            x: 4; y: 4; width: parent.width - 8
            Repeater {
                model: root.contextApp ? [
                    { label: "Open", bold: true, run: () => root.launcher.launchApp(root.contextApp) },
                    { label: root.isPinned(root.contextApp) ? "Unpin from Favorites" : "Pin to Favorites", bold: false,
                      run: () => Pins.toggle(root.pinKeyFor(root.contextApp)) },
                    { label: "Maximize This Group", bold: false,
                      run: () => root.toggleMaximize(root.launcher.plasmaCategory) },
                    { label: "Filter by Name", bold: false,
                      run: () => { root.launcher.inputField.text = root.contextApp.name; root.launcher.inputField.cursorPosition = root.contextApp.name.length; root.launcher.inputField.forceActiveFocus() } }
                ] : []
                Rectangle {
                    id: cxRow
                    required property var modelData
                    width: ctxCol.width; height: Theme.px(23)
                    color: cxMouse.containsMouse ? Theme.accent : "transparent"
                    Text {
                        anchors.left: parent.left; anchors.right: parent.right; anchors.margins: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: cxRow.modelData.label
                        elide: Text.ElideRight
                        color: cxMouse.containsMouse ? Theme.onAccent : Theme.fg
                        font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: !!cxRow.modelData.bold
                    }
                    MouseArea {
                        id: cxMouse
                        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            const fn = cxRow.modelData.run
                            root.contextApp = null
                            if (fn) fn()
                        }
                    }
                }
            }
        }
    }
}
