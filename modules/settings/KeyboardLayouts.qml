// KeyboardLayouts.qml — Settings → Keyboard: the layouts, picked by their names (ROADMAP 84; the user, 2026-12-10: the
// niche settings made simple, "choosing the keyboard" above all). What is chosen is a row to reorder and take out (the
// first is the one the session starts on); a click on a chosen one offers its variants; under it every layout the
// system knows (xkb's own list), found by typing its name or its code. Nothing is typed as "pl,us" or ",dvorak" any more:
// those two settings are what this writes.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 8
    readonly property var layoutsItem: Settings.schema.find(i => i.key === "layouts")
    readonly property var variantsItem: Settings.schema.find(i => i.key === "variants")
    // the two settings as they are kept: codes and variants by position ("pl,us" and ",dvorak")
    readonly property var codes: { Settings.values; return String(Settings.get(layoutsItem) || "").split(",").map(s => s.trim()).filter(s => s !== "") }
    readonly property var vars: { Settings.values; const v = String(Settings.get(variantsItem) || "").split(",").map(s => s.trim()); return codes.map((c, i) => v[i] || "") }
    property string query: ""
    property int editing: -1                       // the chosen layout whose variants are shown

    // ---- xkb's list: "! layout" (code, name) and "! variant" (variant, "code: name")
    FileView { id: lst; path: "/usr/share/X11/xkb/rules/evdev.lst"; blockLoading: true; printErrors: false }
    readonly property var known: {
        const layouts = [], variants = {}
        let section = ""
        for (const line of String(lst.text() || "").split("\n")) {
            if (line.charAt(0) === "!") { section = line.slice(1).trim(); continue }
            const m = line.match(/^\s+(\S+)\s+(.*)$/)
            if (!m) continue
            if (section === "layout") layouts.push({ code: m[1], name: m[2].trim() })
            else if (section === "variant") {
                const v = m[2].match(/^(\S+):\s*(.*)$/)
                if (v) (variants[v[1]] = variants[v[1]] || []).push({ variant: m[1], name: v[2].trim() })
            }
        }
        layouts.sort((a, b) => a.name.localeCompare(b.name))
        return { layouts: layouts, variants: variants }
    }
    function nameOf(code) { const l = known.layouts.find(x => x.code === code); return l ? l.name : code }
    function variantName(code, variant) {
        if (!variant) return ""
        const v = (known.variants[code] || []).find(x => x.variant === variant)
        return v ? v.name : variant
    }
    readonly property var found: {
        const q = query.trim().toLowerCase()
        const list = q === "" ? known.layouts : known.layouts.filter(l => l.name.toLowerCase().indexOf(q) >= 0 || l.code.toLowerCase() === q || l.code.toLowerCase().indexOf(q) === 0)
        return list.slice(0, q === "" ? 16 : 60)
    }
    function write(c, v) {
        Settings.set(layoutsItem, c.join(","))
        Settings.set(variantsItem, v.some(x => x !== "") ? v.join(",") : "")
    }
    function add(code) { if (codes.indexOf(code) >= 0) return; write(codes.concat([code]), vars.concat([""])) }
    function take(i) { const c = codes.slice(), v = vars.slice(); c.splice(i, 1); v.splice(i, 1); editing = -1; write(c, v) }
    function move(i, by) {
        const j = i + by
        if (j < 0 || j >= codes.length) return
        const c = codes.slice(), v = vars.slice()
        c.splice(j, 0, c.splice(i, 1)[0]); v.splice(j, 0, v.splice(i, 1)[0])
        editing = -1
        write(c, v)
    }
    function setVariant(i, variant) { const v = vars.slice(); v[i] = variant; write(codes, v) }

    Txt { leftPadding: 2; text: "Keyboard layouts"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    Rectangle {
        width: root.width
        implicitHeight: box.implicitHeight + 24
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim

        Column {
            id: box
            x: 12; y: 12
            width: parent.width - 24
            spacing: 10

            Flow {                                 // what is chosen, in the order the switch key goes through them
                width: parent.width
                spacing: 6
                Repeater {
                    model: root.codes
                    Rectangle {
                        id: chip
                        required property string modelData
                        required property int index
                        readonly property bool open: root.editing === index
                        width: chipRow.implicitWidth + 16
                        height: 32
                        radius: Math.min(Theme.radius, 6)
                        color: open ? Theme.accentSoft : chipHover.hovered ? Theme.bgRaised : Theme.bg
                        border.width: 1
                        border.color: open ? Theme.accent : Theme.lineDim
                        HoverHandler { id: chipHover }
                        TapHandler { onTapped: root.editing = chip.open ? -1 : chip.index }
                        RowLayout {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 6
                            Txt { text: chip.modelData.toUpperCase(); color: Theme.accentInk; font.pixelSize: Theme.fontSmall - 1; font.bold: true }
                            Txt {
                                text: root.nameOf(chip.modelData) + (root.vars[chip.index] ? "  ·  " + root.variantName(chip.modelData, root.vars[chip.index]) : "")
                                font.pixelSize: Theme.fontSmall
                            }
                            Txt { visible: chipHover.hovered && chip.index > 0; text: "◂"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                                  Accessible.name: "Move earlier"; MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: root.move(chip.index, -1) } }
                            Txt { visible: chipHover.hovered && chip.index < root.codes.length - 1; text: "▸"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                                  Accessible.name: "Move later"; MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: root.move(chip.index, 1) } }
                            Txt { visible: root.codes.length > 1; text: Theme.gClose; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                                  Accessible.name: "Take out"; MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: root.take(chip.index) } }
                        }
                    }
                }
                Txt { visible: root.codes.length === 0; text: "The system's own layout is used: pick one below to set yours."; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
            }
            Txt {
                visible: root.codes.length > 0 && root.editing < 0
                text: root.codes.length > 1 ? "The first is the one you start on. Click one for its variants." : "Click it for its variants."
                color: Theme.fgFaint; font.pixelSize: Theme.fontSmall - 1
            }

            Flow {                                 // the variants of the chosen one that was clicked
                visible: root.editing >= 0 && root.editing < root.codes.length
                width: parent.width
                spacing: 5
                Repeater {
                    model: root.editing >= 0 && root.editing < root.codes.length
                        ? [{ variant: "", name: "Standard" }].concat(root.known.variants[root.codes[root.editing]] || []) : []
                    Btn {
                        required property var modelData
                        label: modelData.name
                        fontSize: Theme.fontSmall - 1
                        flat: true
                        active: (root.vars[root.editing] || "") === modelData.variant
                        onClicked: root.setVariant(root.editing, modelData.variant)
                    }
                }
            }

            Rectangle { width: parent.width; height: 1; color: Theme.lineDim }

            Rectangle {                            // every layout, found by typing
                width: Math.min(parent.width, 320)
                height: 28
                radius: Math.min(Theme.radius, 4)
                color: Theme.bg
                border.width: 1
                border.color: finder.activeFocus ? Theme.accent : Theme.lineDim
                TextInput {
                    id: finder
                    anchors.fill: parent
                    anchors.leftMargin: 8; anchors.rightMargin: 8
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.fg
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall
                    clip: true
                    Accessible.name: "Find a layout"
                    onTextChanged: root.query = text
                    Keys.onReturnPressed: if (root.found.length > 0) root.add(root.found[0].code)
                    Txt { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; visible: finder.text === ""; text: "find a layout: Polish, German, us…"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
                }
            }
            Flow {
                width: parent.width
                spacing: 5
                Repeater {
                    model: root.found
                    Btn {
                        required property var modelData
                        label: modelData.name
                        fontSize: Theme.fontSmall - 1
                        flat: true
                        active: root.codes.indexOf(modelData.code) >= 0
                        onClicked: { const i = root.codes.indexOf(modelData.code); if (i >= 0) { if (root.codes.length > 1) root.take(i) } else root.add(modelData.code) }
                    }
                }
            }
            Txt { visible: root.query.trim() === "" && root.known.layouts.length > 16; text: (root.known.layouts.length - 16) + " more: type a name"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall - 1 }
        }
    }
}
