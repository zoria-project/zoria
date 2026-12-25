// SchedPanel.qml — systemd timers (user / system) and crontab; run now, enable, logs,
// edit, and a wizard that creates user timers in ~/.config/systemd/user.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "sched"
    defaultWidth: 720
    defaultHeight: 600
    minWidth: 520
    minHeight: 340
    subtitle: Sched.loading ? "reading timers…" : Sched.user.length + " user · " + Sched.system.length + " system · " + Sched.cron.length + " cron"

    property string tab: "user"       // user | system | cron | new
    property var sel: null
    readonly property var rows: tab === "user" ? Sched.user : tab === "system" ? Sched.system : []
    onRowsChanged: if (sel) sel = rows.find(r => r.timer === sel.timer) || null

    function when(sec) {
        if (!sec) return "—"
        const d = new Date(sec * 1000)
        const diff = sec - Date.now() / 1000
        const a = Math.abs(diff)
        const rel = a < 3600 ? Math.round(a / 60) + "m" : a < 172800 ? Math.round(a / 3600) + "h" : Math.round(a / 86400) + "d"
        return Qt.formatDateTime(d, "ddd dd.MM HH:mm") + (diff > 0 ? "  in " + rel : "  " + rel + " ago")
    }

    headerExtra: [
        Btn { label: "REFRESH"; flat: true; fontSize: 10; onClicked: Sched.reload() }
    ]

    component Field: Rectangle {
        id: fld
        property alias text: input.text
        property string placeholder: ""
        signal edited()
        Layout.fillWidth: true
        implicitHeight: 28
        color: root.paperAlt
        border.width: 1
        border.color: input.activeFocus ? root.rule : root.ruleDim
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            verticalAlignment: TextInput.AlignVCenter
            color: root.ink
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            clip: true
            onTextEdited: fld.edited()
            Txt { visible: parent.text === ""; text: fld.placeholder; color: root.inkFaint; height: parent.height; font.pixelSize: Theme.fontSmall }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        Row {
            spacing: 4
            Repeater {
                model: [["user", "USER TIMERS"], ["system", "SYSTEM TIMERS"], ["cron", "CRONTAB"], ["new", "+ NEW TIMER"]]
                Btn {
                    required property var modelData
                    label: modelData[1]
                    active: root.tab === modelData[0]
                    onClicked: { root.tab = modelData[0]; root.sel = null }
                }
            }
        }

        // ------------------------------------------------ timers table
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.tab === "user" || root.tab === "system"
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                Txt { Layout.preferredWidth: 210; text: Theme.say("TIMER"); color: root.inkDim; font.pixelSize: 10; font.bold: true }
                Txt { Layout.preferredWidth: 190; text: Theme.say("NEXT"); color: root.inkDim; font.pixelSize: 10; font.bold: true }
                Txt { Layout.fillWidth: true; text: "LAST · RESULT"; color: root.inkDim; font.pixelSize: 10; font.bold: true }
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.rows
                boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle {
                    id: r
                    required property var modelData
                    readonly property bool isSel: !!root.sel && root.sel.timer === modelData.timer
                    width: ListView.view.width
                    height: 38
                    radius: Theme.hl
                    color: isSel ? Theme.accent : (ma.containsMouse ? Theme.bgRaised : "transparent")
                    readonly property color ink: isSel ? Theme.onAccent : root.ink
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 4
                        anchors.rightMargin: 4
                        ColumnLayout {
                            Layout.preferredWidth: 210
                            spacing: 0
                            Txt {
                                Layout.fillWidth: true
                                text: (r.modelData.enabled === "enabled" || r.modelData.active === "active" ? "● " : "○ ") + r.modelData.timer.replace(/\.timer$/, "")
                                color: r.ink; font.pixelSize: Theme.fontSmall; font.bold: true; elide: Text.ElideRight
                            }
                            Txt { Layout.fillWidth: true; text: r.modelData.schedule || r.modelData.desc; color: r.isSel ? Theme.onAccent : root.inkFaint; font.pixelSize: 10; elide: Text.ElideRight }
                        }
                        Txt { Layout.preferredWidth: 190; text: root.when(r.modelData.next); color: r.ink; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                        Txt {
                            Layout.fillWidth: true
                            text: (r.modelData.running ? "running · " : "") + root.when(r.modelData.last) + (r.modelData.result && r.modelData.result !== "success" ? "  · " + r.modelData.result : "")
                            color: r.isSel ? Theme.onAccent : (r.modelData.result && r.modelData.result !== "success" ? Theme.critical : root.inkDim)
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                        }
                    }
                    MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: root.sel = r.modelData; onDoubleClicked: Sched.logs(r.modelData) }
                }
                Txt { anchors.centerIn: parent; visible: parent.count === 0 && !Sched.loading; text: "-- no timers --"; color: root.inkFaint; font.pixelSize: Theme.fontSmall }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Txt { text: root.sel ? root.sel.service : "select a timer"; color: root.inkDim; font.pixelSize: 10; height: 22; width: 170; elide: Text.ElideRight }
                Btn { label: "RUN NOW"; fontSize: 10; enabled: !!root.sel; onClicked: Sched.runNow(root.sel) }
                Btn {
                    label: root.sel && root.sel.enabled === "enabled" ? "DISABLE" : "ENABLE"
                    fontSize: 10
                    enabled: !!root.sel && root.sel.enabled !== "static"
                    confirm: !!root.sel && root.sel.enabled === "enabled"
                    onClicked: Sched.setEnabled(root.sel, root.sel.enabled !== "enabled")
                }
                Btn { label: "LOGS"; fontSize: 10; enabled: !!root.sel; onClicked: Sched.logs(root.sel) }
                Btn { label: "EDIT ↗"; fontSize: 10; enabled: !!root.sel; onClicked: Sched.edit(root.sel) }
                Btn { label: "DELETE"; fontSize: 10; danger: true; confirm: true; visible: !!root.sel && root.sel.ours; onClicked: { Sched.removeUserTimer(root.sel); root.sel = null } }
            }
        }

        // ------------------------------------------------ crontab
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.tab === "cron"
            clip: true
            model: Sched.cron
            delegate: RowLayout {
                required property var modelData
                width: ListView.view.width
                height: 24
                Txt { Layout.preferredWidth: 150; text: modelData.when; font.pixelSize: Theme.fontSmall; font.bold: true }
                Txt { Layout.fillWidth: true; text: modelData.cmd; color: root.inkDim; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
            }
            Txt { anchors.centerIn: parent; visible: parent.count === 0; text: "-- no crontab (crontab -e to add) --"; color: root.inkFaint; font.pixelSize: Theme.fontSmall }
        }

        // ------------------------------------------------ wizard
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.tab === "new"
            spacing: 6
            Txt { text: "NEW USER TIMER  //  ~/.config/systemd/user"; color: root.inkDim; font.pixelSize: Theme.fontSmall; font.bold: true }
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 8
                rowSpacing: 6
                Txt { text: "name"; color: root.inkDim; font.pixelSize: Theme.fontSmall }
                Field { id: fName; placeholder: "backup-notes" }
                Txt { text: "command"; color: root.inkDim; font.pixelSize: Theme.fontSmall }
                Field { id: fCmd; placeholder: "rsync -a ~/Documents/notes/ /mnt/backup/notes/" }
                Txt { text: "schedule"; color: root.inkDim; font.pixelSize: Theme.fontSmall }
                Field { id: fWhen; placeholder: "daily · Mon..Fri 09:00 · *-*-* 18:30 · every 15min"; onEdited: previewTimer.restart() }
                Txt { text: "description"; color: root.inkDim; font.pixelSize: Theme.fontSmall }
                Field { id: fDesc; placeholder: "optional" }
            }
            Timer { id: previewTimer; interval: 400; onTriggered: Sched.checkSchedule(fWhen.text) }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: ["hourly", "daily", "weekly", "Mon..Fri 09:00", "*-*-* 18:00", "every 15min", "every 1h"]
                    Btn { required property var modelData; label: modelData; fontSize: 10; flat: false; onClicked: { fWhen.text = modelData; Sched.checkSchedule(modelData) } }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: root.paper
                border.width: 1
                border.color: root.ruleDim
                Txt {
                    anchors.fill: parent
                    anchors.margins: 8
                    verticalAlignment: Text.AlignTop
                    text: Sched.preview || "the schedule preview appears here (systemd-analyze)"
                    color: Sched.preview ? root.ink : root.inkFaint
                    font.pixelSize: Theme.fontSmall
                    wrapMode: Text.WrapAnywhere
                }
            }
            RowLayout {
                Btn {
                    label: "CREATE + ENABLE"
                    onClicked: if (Sched.createUserTimer(fName.text, fCmd.text, fWhen.text, fDesc.text)) root.tab = "user"
                }
                Txt { text: "runs as you, logs: LOGS button or journalctl --user -u <name>"; color: root.inkFaint; font.pixelSize: 10 }
            }
        }

        // ------------------------------------------------ output
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Sched.output !== "" ? Math.min(180, outText.implicitHeight + 34) : 0
            visible: Sched.output !== ""
            color: root.paper
            border.width: 1
            border.color: root.ruleDim
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Txt { Layout.fillWidth: true; text: "$ " + Sched.outputTitle; color: root.inkDim; font.pixelSize: 10; font.bold: true; elide: Text.ElideRight }
                    Btn { label: "×"; flat: true; fontSize: 10; onClicked: Sched.output = "" }
                }
                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentHeight: outText.implicitHeight
                    contentY: Math.max(0, contentHeight - height)
                    boundsBehavior: Flickable.StopAtBounds
                    Text {
                        id: outText
                        width: parent.width
                        text: Sched.output
                        color: root.ink
                        font.family: Theme.font
                        font.pixelSize: 11
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                    }
                }
            }
        }
    }
}
