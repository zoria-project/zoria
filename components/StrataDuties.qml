// StrataDuties.qml — STRATA's tasks and habits for the day shown (services/Duties.qml; ROADMAP 59). A row is ticked with
// a click; what is late says since when; a habit shows its run of days. One field adds: Enter (or TASK) a task for
// this day, HABIT a habit for every day. The bell on a row sets its reminder (optional), typed to the
// minute: "+5" or "+120" are minutes from now, "22:40" is that time; Enter or SET keeps it, OFF takes it away.
// TIMER there starts a HOURGLASS countdown named after the task instead: the minutes typed ("+40"), else 25; when it
// runs out, its minutes are noted beside the task. The calendars' events of the day stand above the list, read only.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services

ColumnLayout {
    id: root
    spacing: 6
    readonly property string day: Journal.viewDate
    readonly property var rowsOf: {
        Duties.tasks; Duties.habits
        return Duties.tasksOn(day).map(t => ({ id: t.id, text: t.text, at: t.at, done: t.done !== "", habit: false, file: t.file || "",
                                               note: [t.spent ? t.spent + " min" : "",
                                                      Duties.late(t, day) ? "since " + Qt.formatDate(Journal.dateOf(t.day), "d MMM") : ""].filter(x => x).join(" · ") }))
            .concat(Duties.habitsOn(day).map(h => ({ id: h.id, text: h.text, at: h.at, done: !!h.checks[day], habit: true,
                                                     note: Duties.run(h, day) > 0 ? Duties.run(h, day) + " d" : "" })))
    }
    readonly property int openCount: rowsOf.filter(r => !r.done).length
    // the row whose reminder is being set; what is typed for it: "+5" (minutes from now) or "22:40"
    property string timing: ""
    property string typed: ""
    readonly property var typedWhen: Duties.when(typed)
    function dial(row) {
        if (timing === row.id) { timing = ""; return }
        typed = row.at
        timing = row.id
    }
    // a HOURGLASS countdown for the task (services/Timers.qml): "+N" minutes, or 25 when nothing is typed
    readonly property bool typedMinutes: typed.trim() === "" || /^\+\d+$/.test(typed.trim())
    function countdown(row) {
        const m = /^\+(\d+)$/.exec(typed.trim())
        if (Duties.startTimer(row.id, m ? Number(m[1]) : 25)) timing = ""
    }
    function keep(id) {
        if (!Duties.setWhen(id, typed)) return
        timing = ""
    }
    // the calendars' own events on this day (Settings: calendars, .ics; services/Agenda.qml), above the list, read only
    readonly property var eventsOf: { Agenda.events; return Agenda.on(Journal.dateOf(day)) }
    Component.onCompleted: Agenda.refreshSoon()
    Txt {
        text: Theme.say("CHECKLIST") + (root.rowsOf.length > 0 ? "  ·  " + (root.openCount > 0 ? root.openCount + " open" : "all done") : "")
        color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true
    }
    Repeater {
        model: root.eventsOf
        RowLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 7
            Accessible.role: Accessible.StaticText
            Accessible.name: modelData.title
            Text { text: Theme.g(0xF00ED); color: Theme.accent; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
            Text {
                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                text: parent.modelData.allDay ? "all day" : Qt.formatTime(parent.modelData.start, "HH:mm") + "–" + Qt.formatTime(parent.modelData.end, "HH:mm")
                color: Theme.fgDim; font.family: Theme.terminalFont; font.pixelSize: Math.max(9, Theme.fontSmall - 1)
            }
            Text {
                Layout.fillWidth: true
                text: parent.modelData.title + (parent.modelData.location ? "  ·  " + parent.modelData.location : "")
                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
            }
        }
    }
    Rectangle {
        Layout.fillWidth: true
        // an empty list takes no room: the field under it says what to do (the strata mockup, 2026-12-21)
        visible: root.rowsOf.length > 0
        Layout.preferredHeight: Math.min(Theme.px(176), Math.max(1, root.rowsOf.length) * Theme.px(26) + (root.timing !== "" ? Theme.px(30) : 0) + 12)
        color: Theme.bgAlt
        border.width: 1; border.color: Theme.lineDim
        radius: Math.min(Theme.radius, 8)
        // a file dragged in from INDEX (or any file manager): onto a task, it becomes what the task is about; onto
        // the rest of the list, a new task "Look at NAME" with it, on this day
        DropArea {
            id: listDrop
            anchors.fill: parent
            keys: ["text/uri-list"]
            onDropped: drop => { if (Duties.addFileTask(Duties.droppedPath(drop.urls), root.day) !== "") drop.accept(Qt.CopyAction) }
        }
        Rectangle {
            anchors.fill: parent
            visible: listDrop.containsDrag
            color: "transparent"; radius: parent.radius
            border.width: 2; border.color: Theme.accent
        }
        ListView {
            anchors.fill: parent; anchors.margins: 6
            clip: true
            model: root.rowsOf
            boundsBehavior: Flickable.StopAtBounds
            delegate: Item {
                id: duty
                required property var modelData
                width: ListView.view.width
                readonly property bool timing: root.timing === modelData.id
                height: Theme.px(26) + (timing ? Theme.px(30) : 0)
                Accessible.role: Accessible.CheckBox
                Accessible.name: modelData.text
                Accessible.checked: modelData.done
                MouseArea { id: over; width: parent.width; height: Theme.px(26); hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Duties.toggle(duty.modelData.id, root.day) }
                DropArea {
                    id: rowDrop
                    enabled: !duty.modelData.habit
                    width: parent.width; height: Theme.px(26)
                    keys: ["text/uri-list"]
                    onDropped: drop => { const f = Duties.droppedPath(drop.urls); if (f !== "") { Duties.setFile(duty.modelData.id, f); drop.accept(Qt.CopyAction) } }
                }
                Rectangle { width: parent.width; height: Theme.px(26); visible: rowDrop.containsDrag; color: Qt.alpha(Theme.accent, 0.18); radius: 3 }
                RowLayout {
                    width: parent.width; height: Theme.px(26)
                    spacing: 7
                    Rectangle {                    // the tick box: a square for a task, a disc for a habit
                        Layout.preferredWidth: 14; Layout.preferredHeight: 14
                        radius: duty.modelData.habit ? 7 : 2
                        color: duty.modelData.done ? Theme.accent : "transparent"
                        border.width: 1; border.color: duty.modelData.done ? Theme.accent : over.containsMouse ? Theme.fg : Theme.fgDim
                        Text { anchors.centerIn: parent; visible: duty.modelData.done; text: "✓"; color: Theme.onAccent; font.pixelSize: 10; font.bold: true }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: duty.modelData.text
                        color: duty.modelData.done ? Theme.fgFaint : Theme.fg
                        font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        font.strikeout: duty.modelData.done && !duty.modelData.habit
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: text !== ""
                        text: duty.modelData.note
                        color: duty.modelData.habit ? Theme.fgDim : Theme.amber
                        font.family: Theme.font; font.pixelSize: Math.max(9, Theme.fontSmall - 2)
                    }
                    Text {                         // the file or note the task is about: a click opens it
                        visible: !!duty.modelData.file
                        text: Theme.g(0xF0224)
                        color: fileOpen.containsMouse ? Theme.accent : Theme.fgDim
                        font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        Accessible.role: Accessible.Button
                        Accessible.name: "Open what this is about"
                        MouseArea { id: fileOpen; anchors.fill: parent; anchors.margins: -5; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Duties.openFile(duty.modelData.id) }
                    }
                    Text {                         // the reminder: its time, or a bell to set one
                        text: duty.modelData.at !== "" ? Theme.g(0xF009A) + " " + duty.modelData.at : Theme.g(0xF009C)
                        opacity: duty.modelData.at !== "" || duty.timing || over.containsMouse || bell.containsMouse || gone.containsMouse ? 1 : 0
                        color: duty.timing || bell.containsMouse ? Theme.accent : Theme.fgDim
                        font.family: Theme.font; font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                        Accessible.role: Accessible.Button
                        Accessible.name: "Reminder"
                        MouseArea { id: bell; anchors.fill: parent; anchors.margins: -5; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.dial(duty.modelData) }
                    }
                    Text {                         // away with it
                        text: "✕"
                        opacity: over.containsMouse || gone.containsMouse ? 1 : 0
                        color: gone.containsMouse ? Theme.critical : Theme.fgFaint
                        font.pixelSize: Theme.fontSmall
                        MouseArea { id: gone; anchors.fill: parent; anchors.margins: -5; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Duties.remove(duty.modelData.id) }
                    }
                }
                Row {                              // the reminder, under the row whose bell was clicked
                    visible: duty.timing
                    y: Theme.px(26) + 2
                    x: 21
                    spacing: 6
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "remind"; color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1 }
                    Rectangle {
                        width: 74; height: Theme.px(22)
                        color: Theme.bg; radius: Math.min(Theme.radius, 4)
                        border.width: 1; border.color: at.text !== "" && !root.typedWhen ? Theme.critical : at.activeFocus ? Theme.accent : Theme.line
                        TextInput {
                            id: at
                            anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true
                            color: Theme.fg; selectionColor: Theme.accent; selectedTextColor: Theme.onAccent
                            font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall
                            Accessible.name: "Reminder: +minutes or a time"
                            text: root.typed
                            onTextEdited: root.typed = text
                            onAccepted: root.keep(duty.modelData.id)
                            Keys.onEscapePressed: root.timing = ""
                            onVisibleChanged: if (visible) { forceActiveFocus(); selectAll() }
                            Text { visible: at.text === ""; anchors.verticalCenter: parent.verticalCenter; text: "+15 · 22:40"; color: Theme.fgFaint; font: at.font }
                        }
                    }
                    Text {                         // what it comes to
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !!root.typedWhen && root.typed.trim().charAt(0) === "+"
                        text: root.typedWhen ? "at " + root.typedWhen.at + (root.typedWhen.tomorrow ? " tomorrow" : "") : ""
                        color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                    }
                    Btn { label: "SET"; fontSize: 10; enabled: !!root.typedWhen; onClicked: root.keep(duty.modelData.id) }
                    Btn { label: "TIMER"; flat: true; fontSize: 10; enabled: root.typedMinutes; onClicked: root.countdown(duty.modelData) }
                    Btn { visible: duty.modelData.at !== ""; label: "OFF"; flat: true; fontSize: 10; onClicked: { Duties.setAt(duty.modelData.id, ""); root.timing = "" } }
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        Item {                                     // one line to write on: a rule under it, the accent while typing
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.px(26)
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: add.activeFocus ? Theme.accent : Theme.line }
            // a file dropped here (the list being empty, so hidden) is a task about it, as on the list
            DropArea {
                anchors.fill: parent
                keys: ["text/uri-list"]
                onDropped: drop => { if (Duties.addFileTask(Duties.droppedPath(drop.urls), root.day) !== "") drop.accept(Qt.CopyAction) }
            }
            Text { x: 1; anchors.verticalCenter: parent.verticalCenter; text: "+"; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
            TextInput {
                id: add
                anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 4
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                color: Theme.fg
                selectionColor: Theme.accent; selectedTextColor: Theme.onAccent
                font.family: Theme.font; font.pixelSize: Theme.fontSmall
                Accessible.name: "New task or habit"
                onAccepted: root.put(false)
                Text { visible: add.text === ""; anchors.verticalCenter: parent.verticalCenter; text: "something to do…"; color: Theme.fgFaint; font: add.font }
            }
        }
        Btn { label: "TASK"; flat: true; fontSize: 10; enabled: add.text.trim() !== ""; onClicked: root.put(false) }
        Btn { label: "HABIT"; flat: true; fontSize: 10; enabled: add.text.trim() !== ""; onClicked: root.put(true) }
    }
    function put(habit) {
        if (add.text.trim() === "") return
        if (habit) Duties.addHabit(add.text); else Duties.addTask(add.text, root.day)
        add.text = ""
    }
}
