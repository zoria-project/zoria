// StrataPlays.qml — looking through what played on the day STRATA shows (ROADMAP 89; the user's yes to the sketch,
// 2026-12-10): every play in order with the hours between them, or each song once, or each artist, a field to find one
// by, and the whole height of the pane to read in. The rows are worked out in services/Journal.qml (playRows).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services

Item {
    id: root
    readonly property var plays: Config.journalMusic ? (Journal.view.music || []) : []
    readonly property var rows: Journal.playRows(plays, Journal.playsMode, Journal.playsFilter)
    signal back()

    function hm(s) {
        const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60)
        return (h < 10 ? "0" : "") + h + ":" + (m < 10 ? "0" : "") + m
    }
    function span(s) {
        if (s < 60) return "< 1 min"
        const h = Math.floor(s / 3600), m = Math.round(s % 3600 / 60)
        return h > 0 ? h + " h " + m + " min" : m + " min"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Btn { label: "‹ THE DAY"; flat: true; fontSize: 10; onClicked: root.back() }
            Txt {
                Layout.fillWidth: true
                text: Theme.say("WHAT PLAYED") + "  ·  " + root.plays.length + (root.plays.length === 1 ? " play" : " plays")
                    + (root.plays.length > 0 ? "  ·  " + root.span(Journal.playsTotal(root.plays)) : "")
                color: Theme.fgDim
                font.pixelSize: Theme.fontSmall
                font.bold: true
                elide: Text.ElideRight
            }
            Repeater {
                model: [["order", "IN ORDER"], ["song", "BY SONG"], ["artist", "BY ARTIST"]]
                Btn {
                    required property var modelData
                    label: modelData[1]
                    flat: Journal.playsMode !== modelData[0]
                    fontSize: 10
                    onClicked: Journal.playsMode = modelData[0]
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.px(30)
            color: Theme.bgAlt
            border.width: 1
            border.color: find.activeFocus ? Theme.accent : Theme.lineDim
            radius: Math.min(Theme.radius, 8)
            TextInput {
                id: find
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                color: Theme.fg
                selectionColor: Theme.accent
                selectedTextColor: Theme.onAccent
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                text: Journal.playsFilter
                onTextEdited: Journal.playsFilter = text
                Keys.onEscapePressed: { if (text !== "") { text = ""; Journal.playsFilter = "" } else root.back() }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: find.text === ""
                    text: "find a song or an artist"
                    color: Theme.fgFaint
                    font: find.font
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.bgAlt
            border.width: 1
            border.color: Theme.lineDim
            radius: Math.min(Theme.radius, 8)

            ListView {
                id: list
                anchors.fill: parent
                anchors.margins: 6
                clip: true
                spacing: 2
                model: root.rows
                boundsBehavior: Flickable.StopAtBounds

                delegate: Item {
                    id: line
                    required property var modelData
                    required property int index
                    readonly property bool hour: modelData.kind === "hour"
                    readonly property bool sum: modelData.kind === "sum"
                    width: ListView.view.width
                    height: hour ? Theme.px(22) : Theme.px(30)

                    Text {                                          // an hour begins
                        visible: line.hour
                        anchors.left: parent.left; anchors.leftMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: line.hour ? line.modelData.label : ""
                        color: Theme.fgFaint
                        font.family: Theme.terminalFont
                        font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                    }
                    Rectangle {
                        visible: line.hour
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.leftMargin: 58; anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        height: 1
                        color: Theme.lineDim
                    }

                    Rectangle {
                        visible: !line.hour
                        anchors.fill: parent
                        radius: Math.min(Theme.radius, 5)
                        color: rowHover.hovered ? Qt.alpha(Theme.fg, 0.06) : "transparent"
                        HoverHandler { id: rowHover }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            spacing: 10
                            Text {                                  // when it began, or how many times
                                Layout.preferredWidth: Theme.px(44)
                                text: line.hour ? "" : line.sum ? line.modelData.n + "×" : root.hm(line.modelData.s)
                                color: line.sum ? Theme.accent : Theme.fgFaint
                                font.family: Theme.terminalFont
                                font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                            }
                            Text {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 3
                                textFormat: Text.PlainText
                                text: line.hour ? "" : line.modelData.track + (line.modelData.again ? "   · again" : "")
                                color: Theme.fg
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 2
                                textFormat: Text.PlainText
                                text: line.hour ? "" : line.modelData.artist
                                color: Theme.fgDim
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                            }
                            Text {
                                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                                Layout.preferredWidth: Theme.px(70)
                                horizontalAlignment: Text.AlignRight
                                text: line.hour ? "" : root.span(line.modelData.secs)
                                color: Theme.fgFaint
                                font.family: Theme.terminalFont
                                font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                            }
                            Text {                                  // this one play, forgotten at a click (in order only)
                                Layout.preferredWidth: Theme.px(14)
                                opacity: !line.hour && !line.sum ? 1 : 0
                                text: Theme.gClose
                                color: forgetOne.containsMouse ? Theme.critical : Theme.fgFaint
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                                Accessible.name: "Forget this play"
                                MouseArea {
                                    id: forgetOne
                                    anchors.fill: parent; anchors.margins: -5
                                    enabled: !line.hour && !line.sum
                                    hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: Journal.forget(Journal.viewDate, "play:" + line.modelData.index)
                                }
                            }
                        }
                    }
                }
            }

            Text {
                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                anchors.centerIn: parent
                visible: root.rows.length === 0
                text: root.plays.length === 0 ? "No tracks recorded on this day." : "Nothing of that name played on this day."
                color: Theme.fgFaint
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
            }
        }
    }
}
