// NotesPanel.qml — markdown scratchpad: note list on the left, editor on the right, autosave.
//   ^N new   ^S save   ^F filter   F2 rename
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import qs.modules.bar

FloatingPanel {
    id: root
    key: "notes"
    defaultWidth: 760
    defaultHeight: 540
    minWidth: 480
    minHeight: 280
    subtitle: "~/" + Config.notesDir + (Notes.current ? "/" + Notes.current : "")
        + (Notes.dirty ? "  ·  editing" : Notes.status ? "  ·  " + Notes.status : "")

    onVisibleChanged: if (visible) Notes.refresh()
    Component.onDestruction: Notes.flush()

    property string mode: ""          // "", "new", "rename", "delete"
    property string filter: ""
    readonly property var shown: Notes.files.filter(f => filter === "" || f.name.toLowerCase().indexOf(filter.toLowerCase()) >= 0)

    function ago(ms) {
        const s = Math.max(0, (Date.now() - ms) / 1000)
        return s < 60 ? "now" : s < 3600 ? Math.floor(s / 60) + "m" : s < 86400 ? Math.floor(s / 3600) + "h" : Math.floor(s / 86400) + "d"
    }
    function startMode(m) {
        mode = m
        nameField.text = m === "rename" ? Notes.current.replace(/\.md$/, "") : ""
        if (m !== "delete") nameField.forceActiveFocus()
    }
    function commitMode() {
        if (mode === "new") Notes.create(nameField.text)
        else if (mode === "rename") Notes.rename(nameField.text)
        mode = ""
        editor.forceActiveFocus()
    }

    Shortcut { sequence: "Ctrl+N"; enabled: root.visible; onActivated: root.startMode("new") }
    Shortcut { sequence: "Ctrl+S"; enabled: root.visible; onActivated: Notes.flush() }
    Shortcut { sequence: "Ctrl+F"; enabled: root.visible; onActivated: filterField.forceActiveFocus() }
    Shortcut { sequence: "F2"; enabled: root.visible && Notes.current !== ""; onActivated: root.startMode("rename") }

    RowLayout {
        anchors.fill: parent
        spacing: Theme.gap

        // ------------------------------------------------ list
        ColumnLayout {
            Layout.preferredWidth: Math.max(160, Math.min(240, root.width * 0.3))
            Layout.fillHeight: true
            spacing: 6

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 26
                color: root.paperAlt
                border.width: 1
                border.color: filterField.activeFocus ? root.rule : root.ruleDim
                TextInput {
                    id: filterField
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    verticalAlignment: TextInput.AlignVCenter
                    color: root.ink
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall
                    clip: true
                    onTextChanged: root.filter = text
                    Keys.onEscapePressed: { text = ""; editor.forceActiveFocus() }
                    Txt { visible: parent.text === ""; text: "/ filter"; color: root.inkFaint; height: parent.height; font.pixelSize: Theme.fontSmall }
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.shown
                boundsBehavior: Flickable.StopAtBounds
                delegate: ListRow {
                    required property var modelData
                    width: ListView.view.width
                    text: modelData.name.replace(/\.md$/, "")
                    trailing: root.ago(modelData.mtime)
                    current: modelData.name === Notes.current
                    onClicked: { Notes.open(modelData.name); editor.forceActiveFocus() }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 4
                Btn { label: "NEW ^N"; fontSize: 10; onClicked: root.startMode("new") }
                Btn { label: "RENAME"; fontSize: 10; enabled: Notes.current !== ""; onClicked: root.startMode("rename") }
                // "remind me of this note" (ROADMAP 76): a task on today's checklist in STRATA that opens the note; its
                // time is set there, with the bell
                Btn {
                    id: remindBtn
                    property string said: ""
                    label: said === Notes.current && said !== "" ? "ON THE LIST" : "REMIND"
                    fontSize: 10
                    enabled: Notes.current !== "" && said !== Notes.current
                    onClicked: {
                        const id = Duties.addTask("Look at " + Notes.current.replace(/\.md$/, ""), Journal.today)
                        if (id !== "") { Duties.setFile(id, Notes.pathOf(Notes.current)); said = Notes.current }
                    }
                }
                Btn { label: "DELETE"; fontSize: 10; danger: true; confirm: true; enabled: Notes.current !== ""; onClicked: Notes.remove() }
                Btn { label: "FOLDER ↗"; fontSize: 10; onClicked: Icons.openFolder(Notes.dir) }
            }
        }

        // ------------------------------------------------ editor
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                visible: root.mode === "new" || root.mode === "rename"
                spacing: 6
                Txt { text: root.mode === "new" ? "NEW NOTE:" : "RENAME TO:"; font.pixelSize: Theme.fontSmall; font.bold: true }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 26
                    color: root.paperAlt
                    border.width: 1
                    border.color: root.rule
                    TextInput {
                        id: nameField
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        verticalAlignment: TextInput.AlignVCenter
                        color: root.ink
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        clip: true
                        onAccepted: root.commitMode()
                        Keys.onEscapePressed: { root.mode = ""; editor.forceActiveFocus() }
                    }
                }
                Btn { label: "OK"; onClicked: root.commitMode() }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: root.paper
                border.width: 1
                border.color: editor.activeFocus ? root.rule : root.ruleDim

                Flickable {
                    id: flick
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    contentWidth: width
                    // Mouse drag belongs to TextEdit. Keep wheel and touch scrolling.
                    Component.onCompleted: if ("acceptedButtons" in this) acceptedButtons = Qt.NoButton
                    contentHeight: editor.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    function ensureVisible(r) {
                        const bottom = Math.max(0, contentHeight - height)
                        if (contentY >= r.y) contentY = Math.max(0, Math.min(bottom, r.y))
                        else if (contentY + height <= r.y + r.height) contentY = Math.max(0, Math.min(bottom, r.y + r.height - height))
                    }

                    TextEdit {
                        id: editor
                        width: flick.width
                        height: Math.max(implicitHeight, flick.height)
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        selectByMouse: true
                        persistentSelection: true
                        color: root.ink
                        selectionColor: root.ink
                        selectedTextColor: root.paper
                        font.family: Theme.font
                        font.pixelSize: Theme.fontNormal
                        tabStopDistance: 4 * 8
                        property bool syncing: false
                        function syncNote() {
                            if (Notes.loading || text === Notes.text) return
                            syncing = true
                            text = Notes.text
                            syncing = false
                        }
                        Component.onCompleted: syncNote()
                        Connections {
                            target: Notes
                            function onTextChanged() { if (!editor.activeFocus || editor.readOnly) Qt.callLater(editor.syncNote) }
                            function onLoadingChanged() { if (!Notes.loading) Qt.callLater(editor.syncNote) }
                            function onCurrentChanged() { Qt.callLater(editor.syncNote) }
                        }
                        readOnly: Notes.current === "" || Notes.loading
                        onTextChanged: if (!syncing && !readOnly && activeFocus) Notes.edit(text)
                        onCursorRectangleChanged: flick.ensureVisible(cursorRectangle)
                        cursorDelegate: Rectangle {
                            width: 2
                            color: root.ink
                            SequentialAnimation on opacity {
                                loops: Animation.Infinite
                                NumberAnimation { to: 0; duration: 530 }
                                NumberAnimation { to: 1; duration: 530 }
                            }
                        }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    z: -1
                    onClicked: editor.forceActiveFocus()
                }
                Txt {
                    anchors.centerIn: parent
                    visible: Notes.current === ""
                    text: "-- no note selected --"
                    color: root.inkFaint
                }
            }

            Txt {
                Layout.fillWidth: true
                font.pixelSize: 10
                color: root.inkFaint
                text: editor.length + " chars · " + editor.lineCount + " lines · " + (Notes.text.trim() === "" ? 0 : Notes.text.trim().split(/\s+/).length) + " words   ^N new  ^S save  ^F filter  F2 rename"
                elide: Text.ElideRight
            }
        }
    }
}
