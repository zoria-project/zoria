// CellMenu.qml — the launchers of the text-mode presets, drawn in whole character cells.
//   ispf  IBM 3270 (PRESETS 4.8): an ISPF primary-option menu. An action bar, `Option ===>` and a numbered list of the ranked
//         results; a number plus Enter runs that entry, text filters. The prefixes > ; : still work.
//   run   MS-DOS (PRESETS 5.8): a centred double-line box titled Run, a filter line and a list with a cyan selection bar.
// Search, ranking and acceptance are the launcher's own; this only presents them.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: menu
    required property var launcher
    property alias field: field
    readonly property bool ispf: Config.launcherStyle === "menu-numbered"
    property int sel: 0
    readonly property int listRows: 14
    readonly property var entries: launcher.results.slice(0, 99)
    readonly property var cur: entries[sel] || null
    readonly property int cols: ispf ? 64 : 62
    readonly property bool digits: /^\d+$/.test(field.text)

    onEntriesChanged: sel = 0
    function move(d) { sel = Math.max(0, Math.min(entries.length - 1, sel + d)) }
    function accept() {
        // a number plus Enter runs that entry (3270); anything else runs the selection
        if (digits && Config.launcherNumbered) {
            const n = parseInt(field.text, 10)
            if (n >= 1 && n <= entries.length) { launcher.accept(launcher.results.indexOf(entries[n - 1])); return }
        }
        if (cur) launcher.accept(launcher.results.indexOf(cur))
    }
    function focusInput() { field.forceActiveFocus() }
    function label(r) { return String(r.name).replace(/\s+\[.*\]$/, "") }
    Connections {
        target: launcher
        function onQueryChanged() { if (field.text !== launcher.query && !menu.digits) field.text = launcher.query }
    }

    Box {
        id: frame
        ceremonial: true
        width: menu.cols * Cell.w
        height: (menu.listRows + (menu.ispf ? 9 : 6)) * Cell.h
        x: Cell.snapW((parent.width - width) / 2)
        y: Cell.snapH(Math.max(Cell.h, (parent.height - height) / 3))

        // the title, centred in the top border (DOS) or on the first row (3270)
        CellText {
            visible: !menu.ispf
            x: Cell.snapW((frame.width - width) / 2); y: 0
            text: "[ Run ]"; color: Theme.high; background: Theme.bg
        }
        CellText {
            visible: menu.ispf
            x: Cell.snapW((frame.width - width) / 2); y: Cell.h
            text: "Primary Option Menu"; color: Theme.high
        }
        // action bar (3270)
        Row {
            visible: menu.ispf
            x: Cell.w; y: Cell.h * 2
            Repeater {
                model: ["Menu", "Utilities", "Options", "Help"]
                CellText { required property string modelData; text: modelData + "  "; color: Theme.fg; underline: false }
            }
        }
        // the input line
        Row {
            id: line
            x: Cell.w; y: Cell.h * (menu.ispf ? 4 : 1) + (menu.ispf ? 0 : Cell.h / 2)
            height: Cell.h
            CellText { text: menu.ispf ? "Option ===> " : "Run: "; color: Theme.fg }
            Item {
                width: (menu.cols - 4 - (menu.ispf ? 12 : 5)) * Cell.w; height: Cell.h
                Rectangle { anchors.fill: parent; color: Theme.bgAlt; visible: menu.ispf }
                Rectangle { visible: menu.ispf; x: 0; y: parent.height - 2; width: parent.width; height: 1; color: Theme.fg }
                TextInput {
                    id: field
                    anchors.fill: parent
                    color: Theme.high; selectionColor: Theme.accent; selectedTextColor: Theme.onAccent
                    font.family: Theme.font; font.pixelSize: Cell.px
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    cursorDelegate: Rectangle { width: Cell.w; color: Theme.accent }
                    onTextEdited: if (!/^\d+$/.test(text) || !Config.launcherNumbered) menu.launcher.inputField.text = text
                    Keys.onPressed: ev => {
                        if (ev.key === Qt.Key_Escape) { Ui.launcher = false; ev.accepted = true }
                        else if (ev.key === Qt.Key_Down) { menu.move(1); ev.accepted = true }
                        else if (ev.key === Qt.Key_Up) { menu.move(-1); ev.accepted = true }
                        else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) { menu.accept(); ev.accepted = true }
                        else if (ev.key === Qt.Key_Backspace && (ev.modifiers & Qt.ShiftModifier)) { menu.launcher.complete(); ev.accepted = true }
                    }
                }
            }
        }
        // the list
        ListView {
            id: list
            x: Cell.w; y: line.y + Cell.h * 2
            width: frame.width - 2 * Cell.w; height: menu.listRows * Cell.h
            clip: true; interactive: false
            model: menu.entries
            currentIndex: menu.sel
            highlightMoveDuration: 0
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            delegate: Item {
                id: row
                required property var modelData
                required property int index
                readonly property bool on: index === menu.sel
                width: ListView.view.width; height: Cell.h
                CellText {
                    text: (menu.ispf ? String(row.index + 1).padStart(2, " ") + "  " : " ") + menu.label(row.modelData)
                    width: parent.width
                    reverse: row.on
                    color: Theme.fg
                }
                MouseArea { anchors.fill: parent; hoverEnabled: true
                    onEntered: menu.sel = row.index
                    onClicked: { menu.sel = row.index; menu.accept() } }
            }
        }
        // the foot
        CellText {
            x: Cell.w; y: frame.height - Cell.h * 2
            text: menu.ispf ? "Enter a number or a name; PF3=End" : "Enter=Run  Esc=Cancel"
            color: Theme.fgDim
        }
    }
}
