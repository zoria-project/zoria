// AppIcon.qml — app/tray icon.
//
// Three ways to draw it (TUNER → LOOK, "app icons"):
//   theme   your icon theme, with symbolic icons following local ink
//   mono    upstream silhouettes coloured with the local surface ink
//   native  the shell draws its own tile instead — a bracketed box with the first letters,
//           in the DOS face; nothing depends on the icon theme any more
// A tile is also what you get when the icon theme has nothing for a window class, so an
// unpinned window is never an empty hole. Items without a fallbackText (tray, album art)
// always keep their real image.
import QtQuick
import QtQuick.Effects
import Quickshell
import Qt5Compat.GraphicalEffects
import qs.config
import qs.services
import "pixelicons.js" as Pixels

Item {
    id: root
    property string source: ""
    property string fallbackText: ""
    property string iconHint: fallbackText
    // Album covers and notification attachments are content, not theme icons.
    property bool artwork: false
    // pixel (WINDOWS 3.1, AMIGA): the theme's icon at 16 px, scaled up without smoothing: chunky pixel art from any icon theme.
    // gray (NEXTSTEP): the same icon with the colour taken out.
    readonly property bool pixelStyle: Config.iconStyle === "pixel"
    // the bundled original pixel icon for this app, when its name or icon says what it is (assets/pixel-icons & 32/)
    readonly property string pixelKind: pixelStyle && !artwork ? Pixels.kind(fallbackText + " " + iconHint + " " + String(source).split("/").pop()) : ""
    readonly property string resolvedPixelKind: pixelStyle && !artwork ? (pixelKind !== "" ? pixelKind : (img.status !== Image.Ready ? "app" : "")) : ""
    readonly property bool pixelHiRes: Math.max(width, height) >= 24
    readonly property bool grayStyle: Config.iconStyle === "gray"
    property bool mono: Config.iconStyle === "mono"
    // Surface owners supply their local ink (Aero chrome differs from content).
    property color ink: Theme.fg
    readonly property bool tint: !artwork && (mono || (Config.iconThemeMonochrome && Icons.monoThemed(source)) || source.indexOf("-symbolic") >= 0)
    // a plate icon (a square or disc with the picture inside) in a mono style: its prepared mask, not its silhouette
    readonly property string monoMask: tint && source.indexOf("-symbolic") < 0 ? MonoIcons.mask(source) : ""
    readonly property int iconRevision: Config.iconRevision + Icons.generation
    property bool refreshHidden: false
    readonly property string effectiveSource: forceTile || refreshHidden ? "" : (monoMask || source)
    readonly property bool forceTile: Config.iconStyle === "native" && fallbackText !== ""
    readonly property bool tile: fallbackText !== "" && (forceTile || ((effectiveSource === "" || img.status !== Image.Ready) && resolvedPixelKind === ""))

    function computeInitials(raw) {
        const cleaned = String(raw || "").replace(/^(org|com|net|io)\.[a-z0-9_-]+\./i, "").trim()
        if (cleaned === "") return "?"
        const words = cleaned.split(/[\s._\-/]+/).filter(w => w.length > 0)
        if (words.length >= 2)
            return (words[0].charAt(0) + words[1].charAt(0)).toUpperCase()
        const alnum = cleaned.replace(/[^\p{L}\p{N}]/gu, "")
        return (alnum.length > 0 ? alnum : cleaned).slice(0, 2).toUpperCase()
    }
    implicitWidth: 24
    implicitHeight: 24

    Image {
        id: img
        anchors.fill: parent
        source: root.effectiveSource
        asynchronous: true        // loading inside the binding write crashed Qt (see art debounce in Media.qml)
        cache: !root.refreshHidden
        sourceSize.width: root.pixelStyle ? 16 * (root.pixelHiRes ? 2 : 1) : width * 2
        sourceSize.height: root.pixelStyle ? 16 * (root.pixelHiRes ? 2 : 1) : height * 2
        fillMode: Image.PreserveAspectFit
        smooth: !root.pixelStyle
        visible: !root.tile && !root.refreshHidden && !root.tint && root.resolvedPixelKind === ""
        // Keep the effect alive and animate its value. Recreating the layer while an image is
        // cached can leave Qt displaying the previous texture until the source changes.
        // Never tie it to the image's status (or to `tile`, which follows it): a change of output scale makes Qt
        // reload the image while it walks the item tree, the status drops to Loading, the layer goes and its effect is
        // destroyed mid-walk, and Qt aborts ("pure virtual method called"). The layer follows the image's visibility.
        layer.enabled: root.artwork || root.grayStyle
        layer.effect: MultiEffect { saturation: (root.mono && root.artwork) || root.grayStyle ? -1.0 : 0.0 }

        // Assigning the same URL does not invalidate QQuickImage's cache. Hide/show for one
        // event-loop turn after a theme change so even equal fallback paths repaint.
        Connections {
            target: root
            function onIconRevisionChanged() {
                root.refreshHidden = true
                repaint.restart()
            }
        }
        Timer {
            id: repaint
            interval: 0
            onTriggered: root.refreshHidden = false
        }
    }

    Image {                                       // the pixel icon: 32 x 32 at >= 24 px, 16 x 16 below, never smoothed
        anchors.fill: img
        visible: root.resolvedPixelKind !== "" && !root.forceTile
        source: root.resolvedPixelKind !== ""
            ? "file://" + Quickshell.shellPath("assets/pixel-icons/" + (root.pixelHiRes ? "32/" : "") + root.resolvedPixelKind + ".png")
            : ""
        smooth: false
        fillMode: Image.PreserveAspectFit
        cache: true
    }

    ColorOverlay {
        anchors.fill: img
        source: img
        color: root.ink
        visible: root.tint && !root.tile && !root.refreshHidden
    }

    // the shell's own icon: initials in a box with two corner marks
    Item {
        anchors.fill: parent
        visible: root.tile

        Rectangle {
            id: plate
            anchors.fill: parent
            anchors.margins: Math.max(1, parent.width * 0.07)
            color: Theme.bgAlt
            border.width: 1
            border.color: Theme.lineDim
            radius: Theme.radius

            Text {
                anchors.centerIn: parent
                text: root.computeInitials(root.fallbackText)
                color: Theme.fg
                font.family: Theme.fontDisplay
                font.weight: Font.DemiBold
                font.pixelSize: Math.max(9, Math.round(parent.height * 0.48))
            }
        }
        Repeater {
            model: [{ ax: 0, ay: 0 }, { ax: 1, ay: 1 }]
            Item {
                required property var modelData
                readonly property int arm: Math.max(3, plate.width * 0.28)
                x: modelData.ax === 0 ? plate.x : plate.x + plate.width - arm
                y: modelData.ay === 0 ? plate.y : plate.y + plate.height - 1
                Rectangle {
                    width: parent.arm
                    height: 1
                    color: Theme.line
                }
            }
        }
    }
}
