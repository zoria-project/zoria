// CartTile.qml — one tile of CART (modules/cart/CartScreen.qml): a flat block that the D-pad lands on.
//
// The screen finds its tiles by `isCartTile` and moves between them by where they stand, so a page lays its tiles out
// however it likes. A focused tile is lifted a little and ringed in the ink colour; `lit` fills it with the accent
// (the one colour CART uses). `run` is what A / Enter does. Words in `label` and `sub` are also what the caption under
// the tiles says when the tile carries only a picture.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    readonly property bool isCartTile: true
    property string tileKey: ""
    property string label: ""
    property string sub: ""
    property string kicker: ""           // a small spaced word at the top: CONTINUE, DOWNLOADS…
    property string glyph: ""
    property string art: ""              // a picture that fills the tile
    property bool artOnly: false         // the picture says it all: the caption under the tiles names it
    property bool lit: false
    property bool artBand: false         // a lit tile with a picture: the picture on top, the words on the accent below
    property bool primary: false         // where the focus lands when the page opens
    property bool selectable: true
    property var run: null
    property bool focused: false
    property real u: 1
    property real labelSize: 30 * u
    property color fill: Qt.tint(Theme.bg, Qt.rgba(1, 1, 1, 0.09))
    readonly property color ink: lit ? Theme.onAccent : Theme.fg
    default property alias content: extra.data

    z: focused ? 2 : 1
    scale: focused ? 1.02 : 1
    Behavior on scale { NumberAnimation { duration: Theme.anim > 0 ? 140 : 0; easing.type: Easing.OutCubic } }

    Rectangle {
        id: face
        anchors.fill: parent
        color: root.lit ? Theme.accent : root.fill
        clip: true

        Image {
            id: pic
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: root.artBand ? Math.max(parent.height * 0.4, parent.height - words.implicitHeight - 40 * root.u) : parent.height      // a two-line title takes from the picture
            visible: root.art !== "" && status === Image.Ready
            source: root.art === "" ? "" : (root.art.indexOf("/") === 0 ? QuickLook.urlOf(root.art) : root.art)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize.width: Math.max(64, Math.round(root.width * 1.2))
            cache: true
        }
        // the words stay legible over a picture
        Rectangle {
            visible: pic.visible && !root.artOnly && !root.artBand
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: parent.height * 0.6
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.82) }
            }
        }

        Text {
            visible: root.kicker !== "" && !(root.artBand && pic.visible)      // on a band it heads the words below
            x: 22 * root.u; y: 20 * root.u
            width: parent.width - 44 * root.u
            textFormat: Text.PlainText
            text: root.kicker
            color: pic.visible && !root.artBand ? "white" : root.ink
            opacity: 0.85
            font.family: CartStyle.face
            font.pixelSize: Math.round(14 * root.u)
            font.weight: Font.DemiBold
            font.letterSpacing: 2.4 * root.u
            elide: Text.ElideRight
        }
        Text {
            visible: root.glyph !== "" && !pic.visible
            x: 20 * root.u; y: (root.kicker !== "" ? 48 : 18) * root.u
            textFormat: Text.PlainText
            text: root.glyph
            color: root.ink
            font.family: CartStyle.glyphs
            font.pixelSize: Math.round(46 * root.u)
        }
        Column {
            id: words
            visible: !root.artOnly || !pic.visible
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 22 * root.u; bottomMargin: 18 * root.u }
            spacing: 4 * root.u
            Text {
                width: parent.width
                visible: root.kicker !== "" && root.artBand && pic.visible
                bottomPadding: 6 * root.u
                textFormat: Text.PlainText
                text: root.kicker
                color: root.ink
                opacity: 0.85
                font.family: CartStyle.face
                font.pixelSize: Math.round(14 * root.u)
                font.weight: Font.DemiBold
                font.letterSpacing: 2.4 * root.u
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                textFormat: Text.PlainText
                text: root.label
                visible: text !== ""
                color: pic.visible && !root.artBand ? "white" : root.ink
                font.family: CartStyle.face
                font.pixelSize: Math.round(root.labelSize)
                font.weight: Font.Light
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                lineHeight: 1.05
            }
            Text {
                width: parent.width
                textFormat: Text.PlainText
                text: root.sub
                visible: text !== ""
                color: pic.visible && !root.artBand ? "white" : root.ink
                opacity: 0.8
                font.family: CartStyle.face
                font.pixelSize: Math.round(15 * root.u)
                elide: Text.ElideRight
            }
        }
        Item { id: extra; anchors.fill: parent }
    }
    // the ring of the focused tile, a hair outside it
    Rectangle {
        visible: root.focused
        anchors.fill: parent
        anchors.margins: -4 * root.u
        color: "transparent"
        border.width: Math.max(2, Math.round(3 * root.u))
        border.color: Theme.fg
    }
}
