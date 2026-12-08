// Box.qml — basic panel: black background, light 1 px frame, optional corner marks.
// Rounding, the hard drop shadow and the corner marks are TUNER knobs (Theme).
import QtQuick
import QtQuick.Shapes
import Qt5Compat.GraphicalEffects
import qs.config

Rectangle {
    id: root
    property bool brackets: false
    property bool ceremonial: false
    property bool glassChrome: false
    property bool shadowEnabled: true
    property bool plain: false     // no gradient edge (glass)
    property bool bare: false      // a GlassSurface underneath supplies tint, gloss and borders
    color: Theme.bg
    radius: Config.surfaceStyle === "cell" || Config.surfaceStyle === "bevel" || Config.surfaceStyle === "slab" || Config.surfaceStyle === "hud" ? 0 : Config.surfaceStyle === "glass" ? (Theme.aeroBar ? Theme.radius : Math.max(10, Theme.radius)) : Theme.radius
    readonly property bool cell: Config.surfaceStyle === "cell"      // character-cell frame (IBM 3270, MS-DOS)
    border.width: Config.surfaceStyle === "cell" ? 0 : Config.surfaceStyle === "flat" ? (Config.flatBorders ? Theme.border : 0) : Config.surfaceStyle === "bevel" ? Math.max(2, Theme.border) : Theme.border
    readonly property bool gradientEdge: Config.borderGradient.length >= 2 && (Config.surfaceStyle === "glass" || Config.checkerTrim) && !root.plain
    border.color: gradientEdge ? "transparent" : Config.surfaceStyle === "glass" ? Qt.alpha(Theme.fg, 0.25) : Theme.line

    Rectangle {
        anchors.fill: parent
        anchors.margins: root.border.width
        radius: root.radius
        visible: Config.surfaceStyle === "glass" && !root.bare
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha(Theme.fg, 0.14) }
            GradientStop { position: 0.45; color: "transparent" }
            GradientStop { position: 1; color: Qt.alpha(Theme.bg, 0.18) }
        }
    }
    Rectangle {
        // A two-band reflection reads as glossy chrome without claiming real
        // background blur. AERO owns the stronger treatment; other glass
        // presets retain their existing restrained highlight.
        visible: Config.surfaceStyle === "glass" && Config.barStyle === "taskbar" && root.glassChrome && Config.aeroGloss > 0 && !root.bare
        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
        anchors.margins: Math.max(1, root.border.width)
        height: Math.max(3, parent.height * 0.48)
        radius: root.radius
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha("white", Config.aeroGloss) }
            GradientStop { position: 0.72; color: Qt.alpha(Config.aeroGlowTint, Config.aeroGloss * 0.17) }
            GradientStop { position: 1; color: "transparent" }
        }
    }
    Rectangle {
        visible: Config.surfaceStyle === "glass" && Config.barStyle === "taskbar" && !root.bare
        anchors.fill: parent; anchors.margins: 2
        radius: Math.max(0, root.radius - 2)
        color: "transparent"; border.width: 1
        border.color: Qt.alpha(Config.aeroGlowTint, 0.28)
    }
    Rectangle {
        visible: Config.surfaceStyle === "slab"
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        height: Config.slabRule.a > 0 ? 1 : 3
        color: Config.slabRule.a > 0 ? Config.slabRule : Theme.accent
    }
    // Machined multi-edge composite bevel on deep slabs (ATTACHE, SLAB WORKSPACE): top-left highlight and bottom-right shadow inside the outer border.
    Item {
        visible: Config.surfaceStyle === "slab" && Config.bevelDepth >= 2 && !root.bare
        anchors.fill: parent
        anchors.margins: root.border.width
        z: 8
        Rectangle { anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.bevelLight }
        Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.left: parent.left; width: 1; color: Theme.bevelLight }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.bevelDark }
        Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right; width: 1; color: Theme.bevelDark }
    }

    // Soft shadow (PORCELAIN, AURORA GLASS, POLAR LIGHT): a blurred shadow under the box, or a coloured glow when the preset's
    // shadow colour is bright. The window must leave room for it: the bar, the dock and the panels reserve Theme.shadow.
    ShadowRings {
        z: -2
        visible: root.shadowEnabled && Theme.shadowBlur > 0 && !root.cell
        dy: Theme.shadowDy
        radius: root.radius
        blur: Theme.shadowBlur
        color: Theme.shadowColor
    }

    // Neon glow (NEON NOIR): the edge lights up in the glow colour. It marks what is principal, never body text.
    ShadowRings {
        z: -2
        visible: Config.glow > 0 && root.ceremonial && (Config.surfaceStyle === "glass" || Config.surfaceStyle === "hud")     // HUD: NET DIVE, CHROME CITY
        radius: root.radius
        blur: 14
        step: 1
        color: Qt.alpha(Config.glowColor, 1.0 * Config.glow)
    }

    // Two-colour edge (AURORA GLASS, NEON NOIR): the border drawn as a 45 degree gradient
    Canvas {
        id: edge
        visible: root.gradientEdge
        z: 9; anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            if (!root.gradientEdge) return
            const g = ctx.createLinearGradient(0, 0, width, height)
            g.addColorStop(0, Config.borderGradient[0]); g.addColorStop(1, Config.borderGradient[1])
            ctx.strokeStyle = g; ctx.lineWidth = Math.max(1, Theme.border)
            const r = Math.min(root.radius, Math.min(width, height) / 2), o = ctx.lineWidth / 2
            ctx.beginPath()
            ctx.moveTo(o + r, o); ctx.lineTo(width - o - r, o); ctx.arcTo(width - o, o, width - o, o + r, r)
            ctx.lineTo(width - o, height - o - r); ctx.arcTo(width - o, height - o, width - o - r, height - o, r)
            ctx.lineTo(o + r, height - o); ctx.arcTo(o, height - o, o, height - o - r, r)
            ctx.lineTo(o, o + r); ctx.arcTo(o, o, o + r, o, r)
            ctx.closePath(); ctx.stroke()
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Component.onCompleted: requestPaint()
        Connections { target: Config; function onBorderGradientChanged() { edge.requestPaint() } }
        Connections { target: root; function onGradientEdgeChanged() { edge.requestPaint() } }
    }

    // hard offset shadow: two strips outside the box (right and bottom), so a translucent or half-transparent shadow colour
    // never darkens the box itself. The window has to leave room for it: the bar, the dock and the panels do.
    readonly property bool hardShadow: root.shadowEnabled && Config.surfaceStyle !== "flat" && Config.surfaceStyle !== "bevel" && Theme.shadowBlur === 0
        && (root.cell ? Config.shadowCells > 0 && root.ceremonial : Theme.shadow > 0)
    readonly property int shadowX: root.cell ? Config.shadowCells * Cell.w : Theme.shadow       // shadow cells: columns right, one row down
    readonly property int shadowY: root.cell ? Cell.h : Theme.shadow
    readonly property color shadowInk: root.cell ? Theme.shade : Theme.shadowColor
    Rectangle {                                                      // right edge
        z: -1; visible: root.hardShadow
        x: root.width; y: root.shadowY; width: root.shadowX; height: Math.max(0, root.height - root.shadowY + root.shadowY)
        color: root.shadowInk
        radius: root.radius > 0 ? root.radius : 0
    }
    Rectangle {                                                      // bottom edge
        z: -1; visible: root.hardShadow
        x: root.shadowX; y: root.height; width: Math.max(0, root.width - root.shadowX); height: root.shadowY
        color: root.shadowInk
        radius: root.radius > 0 ? root.radius : 0
    }

    // Character-cell frame: box-drawing lines run through the middle of the outer ring of cells. Double lines (1 px,
    // 2 px gap, 1 px) on principal surfaces when bordersDouble is on; single otherwise.
    Item {
        id: cellFrame
        visible: root.cell && !root.bare
        anchors.fill: parent; z: 9
        readonly property bool dbl: Config.bordersDouble && root.ceremonial
        readonly property int ix: Math.max(0, Math.floor(Cell.w / 2) - (dbl ? 2 : 0))
        readonly property int iy: Math.max(0, Math.floor(Cell.h / 2) - (dbl ? 2 : 0))
        Rectangle {
            x: cellFrame.ix; y: cellFrame.iy
            width: parent.width - 2 * cellFrame.ix; height: parent.height - 2 * cellFrame.iy
            color: "transparent"; border.width: 1; border.color: Theme.line
        }
        Rectangle {
            visible: cellFrame.dbl
            x: cellFrame.ix + 3; y: cellFrame.iy + 3
            width: parent.width - 2 * (cellFrame.ix + 3); height: parent.height - 2 * (cellFrame.iy + 3)
            color: "transparent"; border.width: 1; border.color: Theme.line
        }
    }

    // Gilded double-rim mirror frame + warped Looking-Glass chessboard ribbon + card-diamond corner pips (LOOKING GLASS family)
    Rectangle {
        visible: Config.checkerTrim && !root.cell && !root.bare
        z: 8
        anchors.fill: parent
        anchors.margins: Math.max(2, root.border.width + 2)
        radius: Math.max(0, root.radius - 2)
        color: "transparent"
        border.width: 1
        border.color: Qt.alpha(Theme.amber, root.ceremonial ? 0.36 : 0.22)
    }
    Canvas {
        id: checkerCanvas
        visible: Config.checkerTrim && root.ceremonial && !root.cell && !root.bare
        z: 8
        anchors.fill: parent
        anchors.margins: Math.max(1, root.border.width)
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            if (!visible || width < 24 || height < 12) return
            const inset = Math.max(5, root.radius * 0.8)
            const span = Math.max(0, width - inset * 2)
            // Perspective-warped chessboard strip along the top inner edge, plus faint mirrored reflection along the bottom
            let x = inset, idx = 0
            while (x < inset + span - 1) {
                const t = (x - inset) / Math.max(1, span)
                const w = Math.max(4, Math.round(4 + 9 * Math.sin(Math.PI * t)))
                const cw = Math.min(w, inset + span - x)
                ctx.fillStyle = (idx % 2 === 0) ? Qt.alpha(Theme.accent, 0.32) : Qt.alpha(Theme.amber, 0.16)
                ctx.fillRect(x, 0, cw, 2)
                ctx.fillStyle = (idx % 2 === 1) ? Qt.alpha(Theme.accent, 0.22) : "transparent"
                ctx.fillRect(x, 2, cw, 2)
                ctx.fillStyle = (idx % 2 === 0) ? Qt.alpha(Theme.amber, 0.16) : Qt.alpha(Theme.accent, 0.12)
                ctx.fillRect(x, height - 2, cw, 2)
                x += cw
                idx++
            }
            // Playing-card diamond pips at all four inner corners
            ctx.fillStyle = Qt.alpha(Theme.amber, 0.52)
            for (const dx of [inset + 2, width - inset - 2]) {
                for (const dy of [6, height - 6]) {
                    if (height < 28 && dy === 6) continue
                    ctx.beginPath()
                    ctx.moveTo(dx, dy - 3); ctx.lineTo(dx + 2.5, dy); ctx.lineTo(dx, dy + 3); ctx.lineTo(dx - 2.5, dy)
                    ctx.closePath(); ctx.fill()
                }
            }
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Component.onCompleted: requestPaint()
        Connections { target: Config; function onCheckerTrimChanged() { checkerCanvas.requestPaint() } }
        Connections { target: Theme; function onAccentChanged() { checkerCanvas.requestPaint() } }
    }

    Brackets { visible: root.brackets && Theme.brackets; z: 10 }

    // A light along the top edge (SLAB WORKSPACE's machined magnesium, SKY GLASS's rim): inside the corners' curve
    Rectangle {
        visible: Config.edgeLight.a > 0 && !root.cell && !root.bare
        z: 9
        anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
        anchors.topMargin: root.border.width
        anchors.leftMargin: Math.max(root.border.width, root.radius * 0.7); anchors.rightMargin: Math.max(root.border.width, root.radius * 0.7)
        height: 1
        color: Config.edgeLight
    }

    // Cut corners (GHOST, PROGMAN): the top-left and bottom-right corners cut off at 45 degrees, the frame drawn along
    // the cut. Square surfaces only; the box is masked, so nothing of it shows past the cut.
    readonly property int cut: root.radius === 0 && !root.cell && !root.bare ? Math.min(Config.cornerCut, Math.floor(Math.min(width, height) / 3)) : 0
    layer.enabled: root.cut > 0
    layer.effect: OpacityMask {
        maskSource: Shape {
            width: root.width; height: root.height
            ShapePath {
                fillColor: "black"; strokeWidth: -1
                startX: root.cut; startY: 0
                PathLine { x: root.width; y: 0 }
                PathLine { x: root.width; y: root.height - root.cut }
                PathLine { x: root.width - root.cut; y: root.height }
                PathLine { x: 0; y: root.height }
                PathLine { x: 0; y: root.cut }
                PathLine { x: root.cut; y: 0 }
            }
        }
    }
    Repeater {
        model: root.cut > 0 && root.border.width > 0 ? 2 : 0
        Rectangle {
            required property int index
            z: 11
            width: root.cut * Math.SQRT2 + root.border.width; height: root.border.width
            color: root.border.color
            transformOrigin: Item.Center
            rotation: -45
            x: index === 0 ? (root.cut - width) / 2 : root.width - (root.cut + width) / 2
            y: index === 0 ? root.cut / 2 - height / 2 : root.height - root.cut / 2 - height / 2
        }
    }

    // Motif / Windows 3.x / Workbench surfaces are built from light and dark
    // edges, not from a modern outline and rounded shadow.
    MotifBevel { visible: Config.surfaceStyle === "bevel"; z: 9; anchors.fill: parent; base: root.color }
}
