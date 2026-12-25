// CalendarPopup.qml — month calendar (Monday first, ISO week numbers). Days with events carry a dot (services/Agenda.qml);
// a click on a day lists what is on it under the grid, today's by default.
import QtQuick
import qs.config
import qs.services
import qs.components

BarPopup {
    id: root
    name: "calendar"
    popupWidth: 330

    property date today: new Date()
    property int year: today.getFullYear()
    property int month: today.getMonth()

    property date selected: today
    readonly property var dayEvents: { Agenda.events; return Agenda.on(selected) }
    // STRATA's checklist for the chosen day (services/Duties.qml): what you put on that day shows here too
    readonly property string selectedKey: Journal.dateKey(selected)
    readonly property var dayTasks: { Duties.tasks; return Duties.tasksOn(selectedKey) }
    readonly property var owed: { const out = {}; for (const t of Duties.tasks) if (!t.done && t.day !== "") out[t.day] = true; return out }
    onVisibleChanged: if (visible) { today = new Date(); selected = today; year = today.getFullYear(); month = today.getMonth(); Agenda.refreshSoon() }

    function shift(delta) {
        let m = month + delta, y = year
        while (m < 0) { m += 12; y-- }
        while (m > 11) { m -= 12; y++ }
        month = m
        year = y
    }
    function isoWeek(d) {
        const t = new Date(Date.UTC(d.getFullYear(), d.getMonth(), d.getDate()))
        const day = t.getUTCDay() || 7
        t.setUTCDate(t.getUTCDate() + 4 - day)
        const y0 = new Date(Date.UTC(t.getUTCFullYear(), 0, 1))
        return Math.ceil(((t - y0) / 86400000 + 1) / 7)
    }
    // 6 weeks × 7 days starting on the Monday before the 1st
    readonly property var cells: {
        const first = new Date(year, month, 1)
        const offset = (first.getDay() + 6) % 7
        const start = new Date(year, month, 1 - offset)
        const out = []
        for (let i = 0; i < 42; i++) out.push(new Date(start.getFullYear(), start.getMonth(), start.getDate() + i))
        return out
    }

    Txt {
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: Qt.formatDate(root.today, "dddd")
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
    }
    Txt {
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: Qt.formatDate(root.today, "dd.MM.yyyy")
        font.family: Theme.fontDisplay
        font.pixelSize: 26
    }

    // month switcher spans exactly the grid: < flush left, > flush right, title centred between
    Item {
        width: grid.width
        height: 26
        anchors.horizontalCenter: parent.horizontalCenter
        Btn { id: prevBtn; anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; label: "<"; onClicked: root.shift(-1) }
        Txt {
            anchors.left: prevBtn.right
            anchors.right: nextBtn.left
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignHCenter
            text: Qt.formatDate(new Date(root.year, root.month, 1), "MMMM yyyy").toUpperCase()
            font.bold: true
            MouseArea { anchors.fill: parent; onClicked: root.shift(0 - (root.year - root.today.getFullYear()) * 12 - (root.month - root.today.getMonth())) }
        }
        Btn { id: nextBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; label: ">"; onClicked: root.shift(1) }
    }

    Column {
        id: grid
        spacing: 2
        anchors.horizontalCenter: parent.horizontalCenter

        Row {
            spacing: 2
            Repeater {
                model: ["WK", "MO", "TU", "WE", "TH", "FR", "SA", "SU"]
                Txt {
                    required property var modelData
                    width: Theme.px(36)
                    height: Theme.px(22)
                    horizontalAlignment: Text.AlignHCenter
                    text: modelData
                    color: Theme.fgFaint
                    font.pixelSize: 10
                    font.bold: true
                }
            }
        }

        Repeater {
            model: 6
            Row {
                id: week
                required property int index
                readonly property var days: root.cells.slice(index * 7, index * 7 + 7)
                spacing: 2

                Txt {
                    width: Theme.px(36)
                    height: Theme.px(28)
                    horizontalAlignment: Text.AlignHCenter
                    text: root.isoWeek(week.days[0])
                    color: Theme.fgFaint
                    font.pixelSize: 10
                }

                Repeater {
                    model: week.days
                    Rectangle {
                        id: dayCell
                        required property var modelData
                        required property int index
                        readonly property bool inMonth: modelData.getMonth() === root.month
                        readonly property bool isToday: modelData.toDateString() === root.today.toDateString()
                        readonly property bool isSelected: modelData.toDateString() === root.selected.toDateString()
                        readonly property bool busy: { Agenda.events; return Agenda.busy(modelData) }
                        readonly property bool owes: !!root.owed[Journal.dateKey(modelData)]      // a task of yours still open that day
                        width: Theme.px(36)
                        height: Theme.px(28)
                        radius: Theme.tonal ? 8 : Math.min(8, Theme.hl)
                        color: isToday ? Theme.accent : (dayMouse.containsMouse ? Theme.bgRaised : "transparent")
                        border.width: isToday ? 0 : (isSelected ? 1 : dayMouse.containsMouse ? 1 : 0)
                        border.color: isSelected ? Theme.accent : Theme.lineDim
                        Rectangle {                     // something is on this day
                            visible: dayCell.busy
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.horizontalCenterOffset: dayCell.owes ? -4 : 0
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 2
                            width: 4; height: 4; radius: 2
                            color: dayCell.isToday ? Theme.onAccent : Theme.accent
                        }

                        Rectangle {                     // something of your own to do that day: a ring
                            visible: dayCell.owes
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.horizontalCenterOffset: dayCell.busy ? 4 : 0
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 1
                            width: 6; height: 6; radius: 3
                            color: "transparent"
                            border.width: 1
                            border.color: dayCell.isToday ? Theme.onAccent : Theme.amber
                        }

                        Txt {
                            anchors.centerIn: parent
                            text: dayCell.modelData.getDate()
                            font.pixelSize: Theme.fontSmall
                            font.bold: dayCell.isToday
                            color: dayCell.isToday ? Theme.onAccent
                                : !dayCell.inMonth ? Theme.fgFaint
                                : dayCell.index >= 5 ? Theme.fgDim : Theme.fg
                        }
                        // picked as the button goes down, not when it comes up: a popup that is resized or moved while the button is
                        // held can lose the release, and the pick with it (seen with a real pointer, now and then)
                        MouseArea { id: dayMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onPressed: root.selected = dayCell.modelData }
                    }
                }
            }
        }
    }

    // ---- what is on the chosen day. It keeps room for a few lines whatever the day holds: a popup that changes its
    // height at every pick is moved by the compositor at every pick.
    Column {
        id: dayList
        width: parent.width
        spacing: 4
        height: Math.max(implicitHeight, Theme.px(112))
        Txt {
            width: parent.width
            text: Theme.say(root.selected.toDateString() === root.today.toDateString() ? "TODAY" : Qt.formatDate(root.selected, "dddd d MMMM").toUpperCase())
                + (root.dayEvents.length + root.dayTasks.length ? "  ·  " + (root.dayEvents.length + root.dayTasks.length) : "")
            color: Theme.fgDim
            font.pixelSize: Theme.fontSmall
            font.bold: true
        }
        Repeater {
            model: root.dayEvents.slice(0, 5)
            Row {
                required property var modelData
                width: parent.width
                spacing: 8
                Rectangle { width: 3; height: evText.implicitHeight; radius: 1; color: Theme.accent }
                Column {
                    id: evText
                    width: parent.width - 11
                    Txt { width: parent.width; text: modelData.title; elide: Text.ElideRight; font.pixelSize: Theme.fontSmall; font.bold: true }
                    Txt {
                        width: parent.width
                        text: (modelData.allDay ? "all day" : Qt.formatTime(modelData.start, "HH:mm") + "–" + Qt.formatTime(modelData.end, "HH:mm"))
                            + (modelData.location !== "" ? "  ·  " + modelData.location : "")
                        color: Theme.fgDim
                        elide: Text.ElideRight
                        font.pixelSize: Math.max(10, Theme.fontSmall - 1)
                    }
                }
            }
        }
        Repeater {                              // your checklist for that day: a click ticks it
            model: root.dayTasks.slice(0, 6)
            Item {
                id: taskRow
                required property var modelData
                readonly property bool done: modelData.done !== ""
                width: parent.width
                height: 20
                MouseArea { id: taskMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Duties.toggle(taskRow.modelData.id, root.selectedKey) }
                Rectangle {
                    y: 3; width: 13; height: 13; radius: 2
                    color: taskRow.done ? Theme.accent : "transparent"
                    border.width: 1; border.color: taskRow.done ? Theme.accent : taskMouse.containsMouse ? Theme.fg : Theme.fgDim
                    Text { anchors.centerIn: parent; visible: taskRow.done; text: "✓"; color: Theme.onAccent; font.pixelSize: 9; font.bold: true }
                }
                Txt {
                    x: 21; width: parent.width - 21 - (when.visible ? when.width + 6 : 0)
                    anchors.verticalCenter: parent.verticalCenter
                    text: taskRow.modelData.text
                    elide: Text.ElideRight
                    color: taskRow.done ? Theme.fgFaint : Theme.fg
                    font.pixelSize: Theme.fontSmall
                    font.strikeout: taskRow.done
                }
                Txt {
                    id: when
                    visible: taskRow.modelData.at !== ""
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    text: taskRow.modelData.at
                    color: Theme.fgDim
                    font.pixelSize: Math.max(10, Theme.fontSmall - 1)
                }
            }
        }
        Txt {
            visible: root.dayEvents.length > 5
            text: "+" + (root.dayEvents.length - 5) + " more"
            color: Theme.fgFaint
            font.pixelSize: Theme.fontSmall
        }
        Txt {
            visible: root.dayEvents.length === 0 && root.dayTasks.length === 0
            width: parent.width
            wrapMode: Text.Wrap
            text: Agenda.error !== "" ? Agenda.error
                : Agenda.sources === 0 ? "No calendars found. Events from Evolution, Thunderbird or khal show here (Settings → Date and language → calendars)."
                : "Nothing on this day."
            color: Theme.fgFaint
            font.pixelSize: Theme.fontSmall
        }
        Btn {
            visible: Agenda.feeds.length > 0
            label: Agenda.syncing ? "SYNCING…" : Agenda.stale ? "OFFLINE COPY · RETRY" : "SYNC CALENDARS"
            flat: true; fontSize: 10; enabled: !Agenda.syncing
            onClicked: Agenda.syncNow()
        }
        Btn {                                   // the day in STRATA: its whole checklist, a new task for it
            label: "OPEN IN STRATA"
            flat: true
            fontSize: 10
            onClicked: { Journal.openDay(root.selectedKey); Ui.popup = "" }
        }
    }
}
